# syntax=docker/dockerfile:1.7
#
# Commit-image Dockerfile (SMALL form, PREFERRED) — builds ON TOP of the org C/C++ base
# image (ghcr.io/savantenvs/base). The base already provides debian + clang/llvm +
# libFuzzer/afl++ + the identities + the build-contract ENV, so this only adds the
# per-commit build (built on top of the prebuilt base, rather than building the toolchain in-image).
#
# Build (from the repo root):
#   DOCKER_BUILDKIT=1 docker build -f mayhem/Dockerfile \
#       --build-arg COMMIT=$(git rev-parse HEAD) \
#       [--build-arg SOURCE_DATE_EPOCH=$(date +%s)] \
#       -t mytag .

# The org base, pinned to a fixed DATE-tagged base (YYYYMMDD; shared by all integrations
# minted against it). Use the current dated tag; pin by digest in production: ...base@sha256:<digest>.
FROM ghcr.io/savantenvs/base:20261023

ARG COMMIT
ARG REPO_URL
# SOURCE_DATE_EPOCH stays an ARG (available to build.sh); do NOT bake it as an ENV — an
# empty value breaks clang ("must be a non-negative decimal integer") both here and for
# any in-image rebuild. build.sh unsets it when empty.
ARG SOURCE_DATE_EPOCH

# Sanitizer override: the base exports SANITIZER_FLAGS (ASan+UBSan, halting) as the default.
# To change it for a build (e.g. ASan-only, or add MSan): --build-arg SANITIZER_FLAGS="...".
# Declare it WITHOUT a default (no '='): an undefaulted ARG lets the base ENV flow through to
# build.sh when not passed, and an explicit --build-arg overrides it. (An empty default — `=` —
# would instead shadow the base ENV and silently wipe the sanitizers.)
ARG SANITIZER_FLAGS
# Coverage (optional, off by default): instrument the TEST build to measure how much of the project
# the suite exercises — --build-arg COVERAGE_FLAGS="-fprofile-instr-generate -fcoverage-mapping".
# Empty by default (no effect on the normal oracle build); build.sh appends it to the test build only.
ARG COVERAGE_FLAGS=
# Build parallelism (optional). build.sh falls back to nproc when unset: --build-arg MAYHEM_JOBS=8
ARG MAYHEM_JOBS=

# basalt's harnesses need Eigen, OpenCV, TBB, fmt, opengv, gtest and (for the rosbag
# reader) Boost, bzip2, lz4 and console_bridge from apt. Everything else is cached under
# /opt/toolchains/deps, pinned to what upstream's vcpkg build uses:
#  - basalt-headers (upstream's own vcpkg overlay port, same commit), Sophus, magic_enum;
#  - cereal 1.3.2 with its OWN bundled rapidjson (vcpkg's cereal port, same sha512) --
#    NOT Debian's libcereal-dev, which is devendored onto Debian's 2016 rapidjson 1.1.0;
#  - ros_comm + roscpp_core sources at the commits upstream's vcpkg/ports/rosbag pins
#    (build.sh compiles rosbag_storage from them, as that port's CMakeLists does).
# Upstream's vcpkg manifest build needs the network and pulls Pangolin and realsense2
# for the GUI tools, which the harnesses do not use.
USER root
RUN [ -n "$SOURCE_DATE_EPOCH" ] && repro-sources-list.sh || true ; \
    apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -yq --no-install-recommends \
      libeigen3-dev libopencv-dev libtbb-dev libfmt-dev libopengv-dev libgtest-dev \
      libboost-date-time-dev libboost-filesystem-dev libboost-program-options-dev \
      libboost-regex-dev libboost-thread-dev libbz2-dev liblz4-dev libconsole-bridge-dev \
      git curl ca-certificates \
 && rm -rf /var/lib/apt/lists/*
ARG BASALT_HEADERS_COMMIT=aa441ba3e51050c47ba1902537792a2e4db7e43d
ARG SOPHUS_VER=1.24.6
ARG SOPHUS_SHA256=3f3098bdac2c74d42a921dbfb0e5e4b23601739e35a1c1236c2807c399da960c
ARG MAGIC_ENUM_VER=0.9.7
ARG MAGIC_ENUM_SHA256=b403d3dad4ef542fdc3024fa37d3a6cedb4ad33c72e31b6d9bab89dcaf69edf7
ARG CEREAL_VER=1.3.2
ARG CEREAL_SHA512=98d306d6292789129675f1c5c5aedcb90cfcc1029c4482893a8f9b23f3c9755e5ed4762d7a528f215345cae6392e87cd8d89467115b6f031b41c8673d6b4b109
ARG ROS_COMM_COMMIT=194c776737134a429619f6851f1850734843e210
ARG ROSCPP_CORE_COMMIT=1a74781ce707b1a2198d1bd6799b892b3c1fa195
RUN set -eux; D=/opt/toolchains/deps; \
    d=$D/basalt-headers-aa441ba3; mkdir -p "$d/src"; \
    git -C "$d/src" init -q; \
    git -C "$d/src" fetch -q --depth 1 https://gitlab.com/VladyslavUsenko/basalt-headers.git "$BASALT_HEADERS_COMMIT"; \
    git -C "$d/src" checkout -q FETCH_HEAD; \
    test "$(git -C "$d/src" rev-parse HEAD)" = "$BASALT_HEADERS_COMMIT"; rm -rf "$d/src/.git"; \
    d=$D/sophus-${SOPHUS_VER}; mkdir -p "$d/src"; \
    curl -fsSL -o /tmp/s.tgz https://github.com/strasdat/Sophus/archive/refs/tags/${SOPHUS_VER}.tar.gz; \
    echo "${SOPHUS_SHA256}  /tmp/s.tgz" | sha256sum -c -; tar -xzf /tmp/s.tgz --strip-components=1 -C "$d/src"; \
    d=$D/magic_enum-${MAGIC_ENUM_VER}; mkdir -p "$d/src"; \
    curl -fsSL -o /tmp/m.tgz https://github.com/Neargye/magic_enum/archive/refs/tags/v${MAGIC_ENUM_VER}.tar.gz; \
    echo "${MAGIC_ENUM_SHA256}  /tmp/m.tgz" | sha256sum -c -; tar -xzf /tmp/m.tgz --strip-components=1 -C "$d/src"; \
    d=$D/cereal-${CEREAL_VER}; mkdir -p "$d/src"; \
    curl -fsSL -o /tmp/c.tgz https://github.com/USCiLab/cereal/archive/refs/tags/v${CEREAL_VER}.tar.gz; \
    echo "${CEREAL_SHA512}  /tmp/c.tgz" | sha512sum -c -; tar -xzf /tmp/c.tgz --strip-components=1 -C "$d/src"; \
    for r in "ros_comm ${ROS_COMM_COMMIT} https://github.com/ros/ros_comm.git" \
             "roscpp_core ${ROSCPP_CORE_COMMIT} https://github.com/NikolausDemmel/roscpp_core.git"; do \
      set -- $r; d=$D/$1-$(echo "$2" | cut -c1-7); mkdir -p "$d/src"; \
      git -C "$d/src" init -q; git -C "$d/src" fetch -q --depth 1 "$3" "$2"; \
      git -C "$d/src" checkout -q FETCH_HEAD; \
      test "$(git -C "$d/src" rev-parse HEAD)" = "$2"; rm -rf "$d/src/.git"; \
    done; \
    rm -f /tmp/s.tgz /tmp/m.tgz /tmp/c.tgz; chmod -R a+rX,go-w "$D"
USER mayhem

# Source enters from the build CONTEXT (the CI checkout): the FULL repo (incl. .git
# history) is copied to /mayhem as `mayhem`; build.sh builds in place.
USER mayhem
WORKDIR /mayhem
COPY --chown=2000:2000 . /mayhem

# Anything a Dockerfile step materializes into the tree (downloaded fixtures, generated headers,
# vendored deps) MUST be committed or (re)created by build.sh: rlenv's patch grader runs
# `git clean -ffdX` before every graded build, so a gitignored, untracked file is gone by then and
# every honest patch scores zero (SPEC §6.2 item 16; verify-repo.sh checks it).
#
# OPTIONAL compile-cache pre-fill (SPEC §6.2 item 18). Bases minted with /opt/mayhem/ccache/prefill
# run the build under rlenv's pinned ccache, so the patch grader's first (otherwise cold) rebuild is
# warm — this is what keeps large C/C++ targets inside the build time limit. Older bases fall back to
# the plain build; a missing or stale pre-fill only costs a cold cache. Never enable ccache in
# build.sh or via ENV/PATH, and keep the compiler resolving by name (CC=clang) or nothing is cached.
RUN if [ -x /opt/mayhem/ccache/prefill ]; then /opt/mayhem/ccache/prefill bash mayhem/build.sh; \
    else bash mayhem/build.sh; fi

# Run the project's functional tests at build time IF the repo ships them (mayhem/test.sh is
# optional — omit it only when the repo has no tests meaningful for RL). A failing suite fails the
# image build, so the commit image is guaranteed to build AND pass its own tests.
RUN if [ -f mayhem/test.sh ]; then bash mayhem/test.sh; else echo "no mayhem/test.sh — repo ships no functional tests"; fi

LABEL org.opencontainers.image.source="${REPO_URL}" \
      org.opencontainers.image.revision="${COMMIT}" \
      rlenv.tier="commit" \
      rlenv.source_date_epoch="${SOURCE_DATE_EPOCH}" \
      rlenv.user="mayhem"

USER mayhem
WORKDIR /mayhem
