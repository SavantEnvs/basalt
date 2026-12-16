#!/usr/bin/env bash
# mayhem/build.sh — build basalt's fuzz harnesses and the upstream gtest oracle.
#
# Upstream builds with vcpkg (OpenCV, Pangolin, realsense2, Boost, rosbag, opengv...),
# which needs the network. The harnesses only need the parts of the `basalt` library
# that read images, JSON, datasets and marg data, so this compiles those library
# sources directly (with the sanitizers) against apt packages and the deps baked into
# the image under /opt/toolchains/deps (see mayhem/Dockerfile). Re-runnable and offline.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX MAYHEM_JOBS

DEPS=/opt/toolchains/deps
BH=$DEPS/basalt-headers-aa441ba3/src
SOPHUS=$DEPS/sophus-1.24.6/src
MAGIC=$DEPS/magic_enum-0.9.7/src
# cereal 1.3.2 with its own bundled rapidjson, as upstream's vcpkg cereal port ships it.
CEREAL=$DEPS/cereal-1.3.2/src
# rosbag_storage + roscpp_core at the commits upstream's vcpkg/ports/rosbag pins.
ROSCOMM=$DEPS/ros_comm-194c776/src
ROSCORE=$DEPS/roscpp_core-1a74781/src

cd "$SRC"
INC=(-I"$CEREAL/include" -I"$SRC" -I"$SRC/include" -I"$SRC/thirdparty/apriltag/include"
     -I"$SRC/thirdparty/apriltag/ethz_apriltag2/include"
     -I"$BH/include" -I"$SOPHUS" -I"$MAGIC/include"
     -I"$SRC/thirdparty/ros/include"
     -I"$ROSCOMM/tools/rosbag_storage/include" -I"$ROSCOMM/utilities/roslz4/include"
     -I"$ROSCORE/cpp_common/include" -I"$ROSCORE/rostime/include"
     -I"$ROSCORE/roscpp_serialization/include" -I"$ROSCORE/roscpp_traits/include"
     -I/usr/include/eigen3 -I/usr/include/opencv4)
DEFS=(-DBASALT_INSTANTIATIONS_FLOAT -DBASALT_INSTANTIATIONS_DOUBLE)
LIBS=(-lopencv_features2d -lopencv_imgcodecs -lopencv_imgproc -lopencv_calib3d -lopencv_core
      -lopengv -ltbb -lfmt -lpthread -lm)
ROSBAG_LIBS=(-lboost_filesystem -lboost_program_options -lboost_regex -lboost_thread
             -lboost_date_time -lconsole_bridge -lbz2 -llz4)

# 1) Sanitized library objects: optical flow, keypoints, VioConfig, AprilGrid, apriltag,
#    and rosbag_storage. (The EuRoC/KITTI/UZH/rosbag readers are header-only; the marg
#    data loader TU is included by its harness.)
OUT="$SRC/mayhem/build-fuzz"
mkdir -p "$OUT/obj"
LIB_SRCS=(src/optical_flow/optical_flow.cpp src/utils/keypoints.cpp
          src/utils/vio_config.cpp src/calibration/aprilgrid.cpp
          thirdparty/apriltag/src/apriltag.cpp
          thirdparty/apriltag/ethz_apriltag2/src/*.cc
          "$ROSCOMM"/tools/rosbag_storage/src/*.cpp "$ROSCORE"/rostime/src/*.cpp
          "$ROSCORE"/cpp_common/src/*.cpp "$ROSCORE"/roscpp_serialization/src/*.cpp
          "$ROSCOMM"/utilities/roslz4/src/[a-z]*.c)
# -fsanitize=fuzzer-no-link: SanCov on the library too, so the fuzzer sees its edges.
# The one sanitizer relaxation: roslz4's bundled xxhash.c (the LZ4 frame checksum) reads
# U32s from unaligned addresses by design (XXH_FORCE_NATIVE_FORMAT-style access, fine on
# x86), which UBSan's alignment check flags on EVERY lz4 chunk. `-fno-sanitize=alignment`
# on that one file only; ASan and the rest of UBSan stay halting everywhere.
FUZZ_CXXFLAGS="-std=c++17 -O1 -fsanitize=fuzzer-no-link $SANITIZER_FLAGS $DEBUG_FLAGS"
export FUZZ_CXXFLAGS OUT DEPS
printf '%s\n' "${LIB_SRCS[@]}" | xargs -P "$MAYHEM_JOBS" -I{} bash -c '
  o="$OUT/obj/$(echo "{}" | sed "s|^$DEPS/|ros_|" | tr / _).o"
  case "{}" in *xxhash.c) $CC ${FUZZ_CXXFLAGS/-std=c++17/} -fno-sanitize=alignment "$@" -c "{}" -o "$o";;
               *.c) $CC ${FUZZ_CXXFLAGS/-std=c++17/} "$@" -c "{}" -o "$o";;
               *) $CXX $FUZZ_CXXFLAGS "$@" -c "{}" -o "$o";; esac' _ "${INC[@]}" "${DEFS[@]}"
rm -f "$OUT/libbasalt_fuzz.a"
ar rcs "$OUT/libbasalt_fuzz.a" "$OUT"/obj/src_*.o "$OUT"/obj/thirdparty_*.o
# The bag parser is the code fuzz_rosbag is after, so rosbag_storage and its roscpp_core
# / roslz4 support are built here like the library (sanitizers + SanCov), from the same
# source globs as upstream's vcpkg/ports/rosbag/cmake/CMakeLists.txt.in.
rm -f "$OUT/librosbag_fuzz.a"
ar rcs "$OUT/librosbag_fuzz.a" "$OUT"/obj/ros_*.o

$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OUT/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"

# 2) Harnesses: libFuzzer binary + standalone reproducer each.
build_harness() {
  local name=$1 extra=()
  [ "$name" = fuzz_rosbag ] && extra=("$OUT/librosbag_fuzz.a" "${ROSBAG_LIBS[@]}")
  $CXX $FUZZ_CXXFLAGS "${INC[@]}" "${DEFS[@]}" -c "$SRC/mayhem/harnesses/$name.cpp" -o "$OUT/$name.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OUT/$name.o" "$OUT/lsan_off.o" \
      "$OUT/libbasalt_fuzz.a" "${extra[@]}" "${LIBS[@]}" -o "$OUT/$name"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OUT/standalone_main.o" "$OUT/$name.o" "$OUT/lsan_off.o" \
      "$OUT/libbasalt_fuzz.a" "${extra[@]}" "${LIBS[@]}" -o "$OUT/$name-standalone"
}
pids=()
for h in fuzz_optical_flow fuzz_calib_json fuzz_vio_config fuzz_apriltag fuzz_keypoints fuzz_aprilgrid fuzz_euroc \
         fuzz_kitti fuzz_uzh fuzz_marg_data fuzz_rosbag; do
  build_harness "$h" & pids+=($!)
done
for p in "${pids[@]}"; do wait "$p"; done

# 3) Upstream gtest oracle (normal flags): all six binaries upstream's test/CMakeLists.txt
#    registers and its CI runs with ctest -- test_patch, test_spline_opt, test_vio, test_nfr,
#    test_qr, test_linearization. The last four link the `basalt` library's linearization /
#    vi_estimator / utils TUs (upstream CMakeLists.txt), compiled here without sanitizers.
#    -Wno-missing-template-arg-list-after-template-kw: newer clang rejects upstream's
#    `x.template block(...)` spelling (Eigen 3.4 member call) unless told it is a warning.
TOUT="$SRC/mayhem/build-test"
mkdir -p "$TOUT/obj"
TEST_CXXFLAGS="-std=c++17 -O2 -Wno-missing-template-arg-list-after-template-kw $COVERAGE_FLAGS"
TEST_LIB_SRCS=(src/linearization/landmark_block.cpp src/linearization/linearization_abs_qr.cpp
               src/linearization/linearization_abs_sc.cpp src/linearization/linearization_base.cpp
               src/linearization/linearization_rel_sc.cpp src/vi_estimator/ba_base.cpp
               src/vi_estimator/landmark_database.cpp src/vi_estimator/marg_helper.cpp
               src/vi_estimator/sc_ba_base.cpp src/vi_estimator/sqrt_ba_base.cpp
               src/utils/system_utils.cpp src/utils/vio_config.cpp)
TESTS=(test_patch test_spline_opt test_vio test_nfr test_qr test_linearization)
export TEST_CXXFLAGS TOUT
TEST_SRCS=("${TESTS[@]/#/test/src/}")
printf '%s\n' "${TEST_LIB_SRCS[@]}" "${TEST_SRCS[@]/%/.cpp}" | xargs -P "$MAYHEM_JOBS" -I{} bash -c \
    '$CXX $TEST_CXXFLAGS "$@" -c "{}" -o "$TOUT/obj/$(echo "{}" | tr / _).o"' \
    _ "${INC[@]}" -I"$SRC/include/basalt/utils" "${DEFS[@]}"
rm -f "$TOUT/libbasalt_test.a"
ar rcs "$TOUT/libbasalt_test.a" "$TOUT"/obj/src_*.o
for t in "${TESTS[@]}"; do
  $CXX $COVERAGE_FLAGS "$TOUT/obj/test_src_$t.cpp.o" "$TOUT/libbasalt_test.a" \
      -lgtest -lgtest_main -lopencv_core -ltbb -lfmt -lpthread -o "$TOUT/$t"
done
ls -l "$OUT"/fuzz_* "$TOUT"/test_*
