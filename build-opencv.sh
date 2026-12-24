#!/bin/bash
# build-opencv.sh - build OpenCV (+ opencv_contrib) for qjs-opencv
#
#   ./build-opencv.sh [-n] TARGET [STEP...]
#
# TARGET   host           this machine (Ubuntu desktop, x86_64 glibc), native
#          pi             Raspberry Pi 4, aarch64 glibc, native: run it ON the Pi
#          termux         Termux, aarch64 bionic, native: run it ON the phone
#          pi-cross       the Pi, cross build on the workstation (clang + lld + ~/sysroots/pi)
#          bullseye       x86_64 glibc 2.31 (Debian 11), cross build on the workstation (clang + lld +
#                         /opt/debian-bullseye sysroot, its GCC 10 libstdc++): binaries that run on old distros
#          termux-cross   Termux, cross build on the workstation (NDK + ~/sysroots/termux/usr)
#          android        for inclusion into an Android NDK app: plain NDK toolchain, no Termux
#                         sysroot, bundled 3rdparty libs, static libraries, OpenCV's SDK layout
#                         (<prefix>/sdk/native/{jni,libs,3rdparty}, OpenCV_DIR=<prefix>/sdk/native/jni)
#          mingw64        Windows x86_64: inside an MSYS2 shell a native build (dependencies
#                         with pacman), on Linux a cross build with x86_64-w64-mingw32-{gcc,g++}-posix
#                         (dependencies into the sysroot with msys2-get.sh)
#          mingw32        the same for Windows i686
#                         (the triples x86_64-w64-mingw32 / i686-w64-mingw32 work as names too)
# STEP     configure (default; mingw: installs the dependencies and patches first), deps (mingw:
#          only the dependencies), build, runtime (mingw: copy the runtime DLLs next to OpenCV's; install does
#          it too unless NORUNTIME=1), install, deploy (cross only, not mingw), smoke (cross only;
#          mingw: compiles, runs under wine when there is one), where
#          'configure' also prints the "To be built:" module list.
# -n       print the cmake command instead of running it
#
# The functions download_opencv, prepare_opencv, cuda_opencv, configure_opencv and
# build_opencv can still be sourced and used on their own (. ./build-opencv.sh).
#
# Environment (all optional):
#   version        tag to clone when sourcedir does not exist yet (default 5.1.0)
#   sourcedir      OpenCV checkout. Never modified when it exists (no checkout, no pull).
#                  Default: ../opencv-$version (cloned there when missing), so a build is
#                  always $version (5.1.0) unless sourcedir or version says otherwise. opencv_contrib: ${sourcedir}_contrib.
#   PROFILE        full: the reference build (~/Sources/opencv/cfg.sh: GTK, FFmpeg, GStreamer,
#                  CUDA when found, all modules); min: only the modules qjs-opencv links, no
#                  tests/docs/java/python/CUDA. Default full for 'host', min for the rest.
#   BUILD_LIST     overrides the module list of the min profile
#   TYPE           CMAKE_BUILD_TYPE, default Release
#   JOBS           parallel jobs, default min(cpus, free RAM / 1.2 GB)
#   CMAKE          cmake to use (default: newest of cmake and /opt/cmake-*/bin/cmake)
#   prefix         install prefix on the device (see 'where')
#   STAGE          DESTDIR of a cross install (default /opt/opencv-<ver>-aarch64[-termux]-stage)
#   builddir       default ./build/opencv-<ver>-<target>, or <sourcedir>/build/opencv-<ver>-<target>
#                  when sourcedir is given
#   FORCE=1        install/deploy into a prefix that already exists
#   TARGETS        build only these cmake targets (e.g. "opencv_core opencv_imgproc")
#   CMAKE_ARGS     extra cmake options, e.g. CMAKE_ARGS='-DWITH_ONNX=ON -DORT_INSTALL_DIR=...'
#   ORT_VERSION    ONNX Runtime version, all targets (default 1.32.0), see fetch_onnxruntime
#   OPENCV_DOWNLOAD_PATH  where OpenCV looks for downloads (default <sourcedir>/.cache)
#   ANDROID_ABI    android: arm64-v8a (default), armeabi-v7a, x86_64, x86
#   ANDROID_STL    android: c++_shared (default) or c++_static; the app must use the same
#   SHARED         android: ON builds shared libraries (libopencv_*.so for jniLibs), default OFF (static)
#   NDK            default /mnt/data/opt/android-ndk-r27c; /opt/android-ndk-r27c works too
#   MINGW_SYSROOT  mingw cross: default /usr/<triple>/sys-root/mingw, else /usr/<triple>
#   MSYS2_GET      mingw cross: msys2-get.sh (default: in PATH, else ~/Sources/Scripts/sh/msys2-get.sh)
#   MINGW_DEPS     mingw: extra packages (names without the mingw-w64-<arch>- prefix) to install
#   NODEPS=1       mingw: do not install any package
#   MINGW_PKGBUILD mingw: PKGBUILD whose depends the 'full' profile installs, and the directory
#                  with the patches (default ~/Sources/js-engines/mingw-w64-opencv/PKGBUILD)
#   MINGW_PATCHES  mingw: patches to try (default: the ones of the PKGBUILD that make sense without
#                  Python/VTK); only those that apply cleanly to the checkout are used; none = off
#   BULLSEYE_SYSROOT  bullseye: default /opt/debian-bullseye (needs usr/lib/gcc/x86_64-linux-gnu/<n>)
#   PI_SYSROOT, TERMUX_SYSROOT, NDK, ANDROID_PLATFORM, PI_HOST, TERMUX_HOST, PI_DEPLOY

# Note: to change options of an existing build dir delete its CMakeCache.txt, do not sed-edit it
# (orphaned comment lines break the cache parse).

# ONNX Runtime. OpenCV's own download from github.com/microsoft/onnxruntime releases fails from some
# networks (404) and has no Android package, so the NuGet package microsoft.ml.onnxruntime is repacked
# into the tgz OpenCV's DOWNLOAD_ONNXRUNTIME expects (top dir = name without .tgz, with include/ lib/).
# target -> (file in the nupkg, cache name):
#   host x86_64, bullseye   runtimes/linux-x64/native/*.so          onnxruntime-linux-x64-<ver>.tgz
#   host aarch64  runtimes/linux-arm64/native/*.so        onnxruntime-linux-aarch64-<ver>.tgz
#   pi, pi-cross  runtimes/linux-arm64/native/*.so        onnxruntime-linux-aarch64-<ver>.tgz
#   mingw64       runtimes/win-x64/native/onnxruntime.{dll,lib}   onnxruntime-win-x64-<ver>.tgz
#                 (no win-x86 in the package: mingw32 has no ORT). Handed over as ONNXRT_ROOT_DIR like the
#                 Android one; ld links the MSVC import library onnxruntime.lib, the DLLs go to bin/ (step runtime)
#   termux, -cross runtimes/android/native/onnxruntime.aar, its jni/arm64-v8a/libonnxruntime.so
#                 onnxruntime-android-arm64-<ver>.tgz: OpenCV has no download for it, so it is unpacked
#                 next to the tgz and handed over as ONNXRT_ROOT_DIR (+ HAVE_ONNXRUNTIME=1, see bo_ort_args).
#                 Only configure-tested: not verified that it loads on a phone (Bionic; the .so needs
#                 libdl liblog libandroid libm libc, no libc++_shared)
# other arch / target: no package, ORT is skipped with a log line. The nupkg (~180 MB) stays in the cache.
# Version: ORT_VERSION (default 1.32.0). Cache: OPENCV_DOWNLOAD_PATH (default <sourcedir>/.cache).
bo_ort_target() {
  ort_ver=${ORT_VERSION:-1.32.0}
  ort_dl=${OPENCV_DOWNLOAD_PATH:-$(cd "$sourcedir" && pwd)/.cache}/onnxruntime
  ort_aar=
  case $base:$arch in
  host:x86_64 | bullseye:x86_64) ort_name=onnxruntime-linux-x64-$ort_ver ort_rt=linux-x64 ;;
  host:aarch64 | pi:*) ort_name=onnxruntime-linux-aarch64-$ort_ver ort_rt=linux-arm64 ;;
  termux:*) ort_name=onnxruntime-android-arm64-$ort_ver ort_rt=android ort_aar=1 ;;
  android:aarch64) ort_name=onnxruntime-android-arm64-$ort_ver ort_rt=android ort_aar=1 ;;
  mingw:x86_64) ort_name=onnxruntime-win-x64-$ort_ver ort_rt=win-x64 ort_aar=1 ;;
  *) ort_name= ;;
  esac
  [ -n "$ort_name" ]
}

# cmake options for ONNX Runtime
bo_ort_args() {
  bo_ort_target || return 0
  if [ -n "$ort_aar" ]; then
    # not downloadable by OpenCV (dnn/CMakeLists.txt only knows win/apple/linux x64+aarch64, and would fetch
    # the glibc package for an NDK build): HAVE_ONNXRUNTIME=1 on the command line keeps it from trying,
    # FindONNX then finds lib/ and include/ under ONNXRT_ROOT_DIR
    echo -DWITH_ONNXRUNTIME=ON -DHAVE_ONNXRUNTIME=1 -DONNXRT_ROOT_DIR="$ort_dl/$ort_name"
  else
    # not -DONNXRT_ROOT_DIR: the download branch overwrites it
    echo -DWITH_ONNXRUNTIME=ON -DDOWNLOAD_ONNXRUNTIME=ON -DONNXRUNTIME_VERSION="$ort_ver"
  fi
}

fetch_onnxruntime() {
  local nupkg tgz tmp rc=0 f
  bo_ort_target || { bo_log "ONNX Runtime: no package for $base/$arch, skipped"; return 0; }
  tgz=$ort_dl/$ort_name.tgz
  nupkg=$ort_dl/microsoft.ml.onnxruntime.$ort_ver.nupkg
  if [ -f "$tgz" ] && { [ -z "$ort_aar" ] || [ -d "$ort_dl/$ort_name/lib" ]; }; then return 0; fi
  if [ -n "$DRYRUN" ]; then echo "(fetch $tgz from NuGet microsoft.ml.onnxruntime $ort_ver)"; return 0; fi
  mkdir -p "$ort_dl" || return 1
  tmp=$(mktemp -d) || return 1
  bo_log "ONNX Runtime $ort_ver ($ort_rt) -> $tgz"
  mkdir -p "${tmp:?}/x" "${tmp:?}/$ort_name/include" "${tmp:?}/$ort_name/lib"
  if [ ! -f "$tgz" ]; then
    if { [ -f "$nupkg" ] || { curl -fL --retry 2 -o "$nupkg.part" \
      "https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/$ort_ver/microsoft.ml.onnxruntime.$ort_ver.nupkg" &&
      mv "$nupkg.part" "$nupkg"; }; } &&
      unzip -q -o "$nupkg" 'build/native/include/*' "runtimes/$ort_rt/native/*" -d "${tmp:?}/x" &&
      cp -a "${tmp:?}"/x/build/native/include/. "${tmp:?}/$ort_name/include/" &&
      if [ "$ort_rt" = win-x64 ]; then
        # headers where FindONNX.cmake looks: include/onnxruntime/
        mkdir -p "${tmp:?}/$ort_name/include/onnxruntime" &&
          cp -a "${tmp:?}"/x/build/native/include/. "${tmp:?}/$ort_name/include/onnxruntime/" &&
          cp -a "${tmp:?}"/x/runtimes/win-x64/native/onnxruntime.dll "${tmp:?}"/x/runtimes/win-x64/native/onnxruntime.lib \
            "${tmp:?}"/x/runtimes/win-x64/native/onnxruntime_providers_shared.dll "${tmp:?}/$ort_name/lib/"
      elif [ -n "$ort_aar" ]; then
        unzip -q -o "${tmp:?}/x/runtimes/android/native/onnxruntime.aar" jni/arm64-v8a/libonnxruntime.so -d "${tmp:?}/aar" &&
          cp -a "${tmp:?}/aar/jni/arm64-v8a/libonnxruntime.so" "${tmp:?}/$ort_name/lib/"
      else
        cp -a "${tmp:?}"/x/runtimes/$ort_rt/native/*.so "${tmp:?}/$ort_name/lib/"
      fi &&
      tar -C "${tmp:?}" -czf "${tmp:?}/out.tgz" "$ort_name" &&
      mv "${tmp:?}/out.tgz" "$tgz"; then :; else rc=1; bo_log "ONNX Runtime fetch FAILED"; fi
  fi
  # the Android one is not downloaded by OpenCV: unpack it where ONNXRT_ROOT_DIR points
  [ $rc = 0 ] && [ -n "$ort_aar" ] && { tar -C "$ort_dl" -xzf "$tgz" || rc=1; }
  rm -rf "${tmp:?}"
  return $rc
}

download_opencv() {
  : ${sourcedir=opencv}
  : ${version=5.1.0}

  if [ -d "${sourcedir}" -a '!' -d "${sourcedir}/modules" ]; then
    rm -rf "${sourcedir}/modules"
  fi
  if [ ! -d "${sourcedir}" ]; then
    (set -x; git clone --depth 1 ${version:+-b"$version"} https://github.com/opencv/opencv.git "${sourcedir}") || return 1
  fi
  if [ -d "${sourcedir}_contrib" -a '!' -d "${sourcedir}_contrib/modules" ]; then
    rm -rf "${sourcedir}_contrib/modules"
  fi
  if [ ! -d "${sourcedir}_contrib" ]; then
    (set -x; git clone --depth 1 ${version:+-b"$version"} https://github.com/opencv/opencv_contrib.git "${sourcedir}_contrib") || return 1
  fi
}

prepare_opencv() {
  mkdir -p "$builddir"
  echo "builddir: $builddir" 1>&2

  # absolute: realpath --relative-to gave a wrong path on Termux (/data/data vs /data/user/0)
  relsrcdir=$(cd "$sourcedir" && pwd)

  if [ -z "$EXTRA_MODULES" ]; then
    if [ -d "${sourcedir}_contrib/modules" ]; then
      EXTRA_MODULES=$(realpath "${sourcedir}_contrib/modules")
    fi
  fi
}

# CUDA/cuDNN options, same as cfg-cuda in ../opencv/cfg.sh. CUDA=ON|OFF
# forces it, by default it is used when nvcc and cuDNN are found.
cuda_opencv() {
  : ${CUDNN_INCLUDE_DIR:=/usr/include/x86_64-linux-gnu}
  : ${CUDNN_LIBRARY:=/usr/lib/x86_64-linux-gnu/libcudnn.so}

  if [ -z "$CUDA" ]; then
    if type nvcc >/dev/null 2>&1 && [ -e "$CUDNN_LIBRARY" ]; then CUDA=ON; else CUDA=OFF; fi
  fi
  case "$CUDA" in
  ON | on | YES | yes | 1) ;;
  *) return 0 ;;
  esac

  # nvcc 12.0 only accepts host compilers up to gcc 12
  : ${CUDA_HOST_COMPILER:=$(type -p gcc-12 || echo /usr/bin/gcc)}
  # compute capability of the GPU: nvidia-smi --query-gpu=compute_cap --format=csv
  : ${CUDA_ARCH_BIN:=$(nvidia-smi --query-gpu=compute_cap --format=csv,noheader 2>/dev/null | head -n1)}
  : ${CUDA_ARCH_BIN:=7.5}

  echo -DWITH_CUDA=ON -DWITH_CUDNN=ON -DOPENCV_DNN_CUDA=ON -DWITH_CUBLAS=ON \
    -DCUDA_HOST_COMPILER="$CUDA_HOST_COMPILER" \
    -DCMAKE_CUDA_HOST_COMPILER="$CUDA_HOST_COMPILER" \
    -DCUDNN_INCLUDE_DIR="$CUDNN_INCLUDE_DIR" \
    -DCUDNN_LIBRARY="$CUDNN_LIBRARY" \
    -DCUDA_ARCH_BIN="$CUDA_ARCH_BIN" \
    -DWITH_NVCUVID="${WITH_NVCUVID:-$([ -e /usr/include/nvcuvid.h ] && echo ON || echo OFF)}" \
    -DWITH_NVCUVENC="${WITH_NVCUVENC:-$([ -e /usr/include/nvEncodeAPI.h ] && echo ON || echo OFF)}"
}

# ----------------------------------------------------------------------------
# helpers

bo_log() { echo "build-opencv: $*" 1>&2; }

# cmake: the default one when it is recent enough (3.20), else the newest in /opt/cmake-*/bin
# (the Pi's default is 3.18.4). Not simply the newest: OpenCV 4.x predates cmake 4's removal
# of the old policies.
bo_pick_cmake() {
  [ -n "$CMAKE" ] && return 0
  d=$(command -v cmake 2>/dev/null)
  if [ -n "$d" ]; then
    v=$("$d" --version | sed -n '1s/[^0-9]*\([0-9][0-9.]*\).*/\1/p')
    if [ "$(printf '3.20\n%s\n' "$v" | sort -V | head -n1)" = 3.20 ]; then CMAKE=$d; return 0; fi
  fi
  best=
  bestv=0
  for c in /opt/cmake-*/bin/cmake; do
    [ -x "$c" ] || continue
    v=$("$c" --version 2>/dev/null | sed -n '1s/[^0-9]*\([0-9][0-9.]*\).*/\1/p')
    [ -n "$v" ] || continue
    if [ "$(printf '%s\n%s\n' "$bestv" "$v" | sort -V | tail -n1)" = "$v" ]; then best=$c bestv=$v; fi
  done
  [ -n "$best" ] || best=$d
  [ -n "$best" ] || { bo_log "no cmake found"; return 1; }
  CMAKE=$best
  export PATH=$(dirname "$CMAKE"):$PATH
}

# parallel jobs from the CPU count and the free RAM (about 1.2 GB per C++ compile of OpenCV)
bo_jobs() {
  [ -n "$JOBS" ] && return 0
  cpus=$(nproc 2>/dev/null || echo 2)
  kb=$(sed -n 's/^MemAvailable: *\([0-9]*\).*/\1/p' /proc/meminfo 2>/dev/null)
  if [ -n "$kb" ]; then
    j=$((kb / 1200000))
    [ "$j" -lt 1 ] && j=1
    [ "$j" -lt "$cpus" ] && cpus=$j
  fi
  JOBS=$cpus
}

# CV_VERSION_* of the checkout, e.g. 5.1.0
bo_source_version() {
  h=$sourcedir/modules/core/include/opencv2/core/version.hpp
  [ -r "$h" ] || { echo "${version:-unknown}"; return; }
  maj=$(sed -n 's/^#define CV_VERSION_MAJOR *\([0-9]*\).*/\1/p' "$h")
  min=$(sed -n 's/^#define CV_VERSION_MINOR *\([0-9]*\).*/\1/p' "$h")
  rev=$(sed -n 's/^#define CV_VERSION_REVISION *\([0-9]*\).*/\1/p' "$h")
  echo "$maj.$min.$rev"
}

# The modules qjs-opencv really links (CMakeLists.txt and the #includes of js_*.cpp):
# core imgproc imgcodecs videoio highgui calib3d/calib features2d/features flann dnn
# objdetect photo video stitching, and from opencv_contrib dnn_superres ximgproc xfeatures2d xphoto bgsegm
# freetype alphamat. 4.x and 5.x name some modules differently (features2d/features,
# calib3d/calib, ...); BUILD_LIST ignores names that do not exist, the dependencies
# of the listed modules are added by OpenCV itself.
BO_MIN_LIST=core,imgproc,imgcodecs,videoio,highgui,calib3d,calib,3d,features2d,features,geometry,flann,dnn,objdetect,photo,dnn_superres,video,stitching,stereo,ximgproc,xfeatures2d,xphoto,bgsegm,freetype,alphamat

# ----------------------------------------------------------------------------
# target setup: sets native, base, arch, prefix, stage, builddir, target_args, cross_* ...

bo_setup_target() {
  target=$1
  case $target in
  mingw64 | x86_64-w64-mingw32) target=mingw64 ;;
  mingw32 | i686-w64-mingw32) target=mingw32 ;;
  host | bullseye | pi | termux | pi-cross | termux-cross | android) ;;
  *) bo_log "unknown target '$target' (host bullseye pi termux pi-cross termux-cross android mingw64 mingw32)"; return 1 ;;
  esac
  native=true
  case $target in *-cross | android | bullseye) native=false ;; esac
  # mingw: native only inside an MSYS2 shell (pacman), else a cross build on Linux
  case $target in mingw*) case $(uname -s) in MINGW* | MSYS* | CYGWIN*) ;; *) native=false ;; esac ;; esac
  base=${target%-cross}
  case $base in mingw*) base=mingw ;; esac

  # sources; a sourcedir given by the caller also hosts the build dir (see builddir below)
  [ -n "$sourcedir" ] && sourcedir_given=1
  if [ -z "$sourcedir" ]; then
    if [ "$base" = pi ] && $native; then
      sourcedir=$HOME/ci-work/opencv-${version:-5.1.0}
    else
      sourcedir=$PWD/../opencv-${version:-5.1.0}
    fi
  fi
  download_opencv || return 1
  sourcedir=$(realpath "$sourcedir")
  ver=$(bo_source_version)
  major=${ver%%.*}

  case $base in
  host)
    arch=$(uname -m)
    osname=
    : ${PROFILE:=full}
    : ${prefix:=/opt/opencv-$ver-$arch}
    ;;
  bullseye)
    arch=x86_64
    osname=-bullseye
    # the sysroot has no GTK, GStreamer, TBB, Eigen: min (FFmpeg, V4L, FreeType, ORT are used when found)
    : ${PROFILE:=min}
    : ${prefix:=/opt/opencv-$ver-$arch-bullseye}
    ;;
  pi)
    arch=aarch64
    osname=
    : ${PROFILE:=min}
    # on the Pi itself the prefix is the one the existing /opt tree uses
    : ${prefix:=/opt/opencv-$ver-aarch64}
    if $native; then
      [ "$(uname -m)" = aarch64 ] || { bo_log "target pi runs on the Pi (aarch64), use pi-cross here"; return 1; }
    fi
    ;;
  android)
    : ${ANDROID_ABI:=arm64-v8a}
    case $ANDROID_ABI in
    arm64-v8a) arch=aarch64 ;;
    armeabi-v7a) arch=armv7 ;;
    x86_64 | x86) arch=$ANDROID_ABI ;;
    *) bo_log "unknown ANDROID_ABI '$ANDROID_ABI' (arm64-v8a armeabi-v7a x86_64 x86)"; return 1 ;;
    esac
    osname=-android
    : ${PROFILE:=min}
    : ${SHARED:=OFF}
    [ "$PROFILE" = min ] || { bo_log "target android needs PROFILE=min"; return 1; }
    : ${prefix:=/opt/opencv-$ver-android-$ANDROID_ABI}
    ;;
  termux)
    arch=aarch64
    osname=-termux
    : ${PROFILE:=min}
    : ${TERMUX_PREFIX:=/data/data/com.termux/files/usr}
    # next to, never over, the OpenCV package that lives in the Termux prefix itself
    : ${prefix:=$TERMUX_PREFIX/opt/opencv-$ver}
    if $native; then
      case $(uname -a)$PREFIX in *ndroid* | */com.termux/*) ;; *) bo_log "target termux runs on the phone, use termux-cross here"; return 1 ;; esac
    fi
    ;;
  mingw)
    case $target in
    mingw64) arch=x86_64 ;;
    mingw32) arch=i686 ;;
    esac
    mingw_host=$arch-w64-mingw32
    osname=-mingw
    : ${PROFILE:=min}
    : ${prefix:=/opt/opencv-$ver-$arch-mingw}
    ;;
  esac
  : ${STAGE:=/opt/opencv-$ver-$arch$osname-stage}
  if [ -n "$sourcedir_given" ]; then : ${builddir:=$sourcedir/build/opencv-$ver-$target}; else : ${builddir:=$PWD/build/opencv-$ver-$target}; fi
  : ${TYPE:=Release}

  target_args=()
  cross_cxx=
  cross_flags=
  stage_prefix=$prefix
  $native || stage_prefix=$STAGE$prefix

  if ! $native || [ "$base" = mingw ]; then
    mkdir -p "$builddir"
    bd=$(cd "$builddir" && pwd)
    case $base in
    bullseye) bo_setup_bullseye ;;
    pi) bo_setup_pi_cross ;;
    termux) bo_setup_termux_cross ;;
    android) bo_setup_android ;;
    mingw) bo_setup_mingw ;;
    esac || return 1
  fi
  return 0
}

# x86_64 against an old glibc: clang + lld with --sysroot; --gcc-install-dir names the sysroot's GCC
# (libstdc++ headers, crtbegin, libgcc), clang does not find it by itself there
bo_setup_bullseye() {
  : ${BULLSEYE_SYSROOT:=/opt/debian-bullseye}
  S=$BULLSEYE_SYSROOT
  T=x86_64-linux-gnu
  gccdir=$(ls -d "$S"/usr/lib/gcc/$T/[0-9]* 2>/dev/null | sort -V | tail -n1)
  [ -n "$gccdir" ] && [ -d "$S/usr/lib/$T" ] || { bo_log "no bullseye sysroot at $S (usr/lib/gcc/$T/<n> missing)"; return 1; }
  command -v clang >/dev/null && command -v ld.lld >/dev/null || { bo_log "needs clang and lld"; return 1; }
  bo_log "sysroot $S, gcc ${gccdir##*/}"
  cat >"$bd/bullseye-toolchain.cmake" <<EOF
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_SYSROOT $S)
set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)
set(CMAKE_ASM_COMPILER clang)
set(CMAKE_C_COMPILER_TARGET $T)
set(CMAKE_CXX_COMPILER_TARGET $T)
set(CMAKE_ASM_COMPILER_TARGET $T)
set(CMAKE_C_FLAGS_INIT "--gcc-install-dir=$gccdir")
set(CMAKE_CXX_FLAGS_INIT "--gcc-install-dir=$gccdir")
set(CMAKE_ASM_FLAGS_INIT "--gcc-install-dir=$gccdir")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-fuse-ld=lld")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "-fuse-ld=lld")
set(CMAKE_FIND_ROOT_PATH $S)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
EOF
  cat >"$bd/bullseye-pkg-config" <<EOF
#!/bin/sh
PKG_CONFIG_SYSROOT_DIR=$S
PKG_CONFIG_LIBDIR=$S/usr/lib/$T/pkgconfig:$S/usr/lib/pkgconfig:$S/usr/share/pkgconfig
unset PKG_CONFIG_PATH
export PKG_CONFIG_SYSROOT_DIR PKG_CONFIG_LIBDIR
exec pkg-config "\$@"
EOF
  chmod +x "$bd/bullseye-pkg-config"
  TOOLCHAIN=$bd/bullseye-toolchain.cmake
  PKG_CONFIG=$bd/bullseye-pkg-config
  cross_cxx=clang++
  cross_flags="--target=$T --sysroot=$S --gcc-install-dir=$gccdir -fuse-ld=lld"
  target_args=(-DCMAKE_TOOLCHAIN_FILE:FILEPATH=$TOOLCHAIN -DOPENCV_ENABLE_PKG_CONFIG=ON)
}

# cfg-aarch64 of c-utils/cfg.sh: clang + lld with --target and --sysroot, no cross gcc needed
bo_setup_pi_cross() {
  : ${PI_SYSROOT:=$HOME/sysroots/pi}
  : ${PI_TARGET:=aarch64-linux-gnu}
  [ -d "$PI_SYSROOT/usr/lib" ] || { bo_log "no Pi sysroot at $PI_SYSROOT (make sysroot-pi in js-engines)"; return 1; }
  command -v clang >/dev/null && command -v ld.lld >/dev/null || { bo_log "needs clang and lld"; return 1; }
  cat >"$bd/pi-toolchain.cmake" <<EOF
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
set(CMAKE_SYSROOT $PI_SYSROOT)
set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)
set(CMAKE_ASM_COMPILER clang)
set(CMAKE_C_COMPILER_TARGET $PI_TARGET)
set(CMAKE_CXX_COMPILER_TARGET $PI_TARGET)
set(CMAKE_ASM_COMPILER_TARGET $PI_TARGET)
set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-fuse-ld=lld")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "-fuse-ld=lld")
set(CMAKE_FIND_ROOT_PATH $PI_SYSROOT)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
EOF
  cat >"$bd/pi-pkg-config" <<EOF
#!/bin/sh
PKG_CONFIG_SYSROOT_DIR=$PI_SYSROOT
PKG_CONFIG_LIBDIR=$PI_SYSROOT/usr/lib/$PI_TARGET/pkgconfig:$PI_SYSROOT/usr/lib/pkgconfig:$PI_SYSROOT/usr/share/pkgconfig
unset PKG_CONFIG_PATH
export PKG_CONFIG_SYSROOT_DIR PKG_CONFIG_LIBDIR
exec pkg-config "\$@"
EOF
  chmod +x "$bd/pi-pkg-config"
  TOOLCHAIN=$bd/pi-toolchain.cmake
  PKG_CONFIG=$bd/pi-pkg-config
  cross_cxx=clang++
  cross_flags="--target=$PI_TARGET --sysroot=$PI_SYSROOT -fuse-ld=lld"
  # OpenCV ignores pkg-config when cross compiling unless told; the wrapper points it at the sysroot
  target_args=(-DCMAKE_TOOLCHAIN_FILE:FILEPATH=$TOOLCHAIN -DOPENCV_ENABLE_PKG_CONFIG=ON)
}

# Android NDK app: the NDK's own toolchain file and nothing else. OpenCV keeps its SDK layout on
# Android (sdk/native/jni/OpenCVConfig.cmake, sdk/native/libs/<abi>, sdk/native/3rdparty/libs/<abi>),
# which is what an app's CMakeLists.txt expects: -DOpenCV_DIR=<prefix>/sdk/native/jni, find_package(OpenCV).
# The 3rdparty libraries (zlib, png, jpeg, ...) are built from the bundled sources.
bo_setup_android() {
  : ${NDK:=/mnt/data/opt/android-ndk-r27c}
  # 28, not 24: MediaNDK (videoio) uses AMEDIAFORMAT_KEY_* which libmediandk exports from API 28 only
  # (the NDK camera needs 24, MediaNDK 21)
  : ${ANDROID_PLATFORM:=android-28}
  : ${ANDROID_STL:=c++_shared}
  TOOLCHAIN=$NDK/build/cmake/android.toolchain.cmake
  [ -e "$TOOLCHAIN" ] || { bo_log "no $TOOLCHAIN (set NDK)"; return 1; }
  PKG_CONFIG=
  cross_cxx=
  cross_flags=
  target_args=(
    -DCMAKE_TOOLCHAIN_FILE:FILEPATH=$TOOLCHAIN -DANDROID_ABI=$ANDROID_ABI -DANDROID_PLATFORM=$ANDROID_PLATFORM
    -DANDROID_STL=$ANDROID_STL -DOPENCV_ENABLE_PKG_CONFIG=OFF
  )
}

# cfg-termux of c-utils/cfg.sh: the NDK toolchain file plus the Termux packages' headers and libs.
# The Android toolchain makes OpenCV use its SDK layout (sdk/native/...), so the unix layout is
# set explicitly: lib/, include/opencv<major>, lib/cmake/opencv<major>.
bo_setup_termux_cross() {
  : ${NDK:=/mnt/data/opt/android-ndk-r27c}
  : ${TERMUX_SYSROOT:=$HOME/sysroots/termux/usr}
  : ${ANDROID_ABI:=arm64-v8a}
  : ${ANDROID_PLATFORM:=android-24}
  TOOLCHAIN=$NDK/build/cmake/android.toolchain.cmake
  [ -e "$TOOLCHAIN" ] || { bo_log "no $TOOLCHAIN (set NDK)"; return 1; }
  [ -d "$TERMUX_SYSROOT/lib" ] || { bo_log "no Termux sysroot at $TERMUX_SYSROOT (make sysroot-termux in js-engines)"; return 1; }
  # PKG_CONFIG_LIBDIR, not _PATH: only the sysroot is searched, the host's .pc files (libgphoto2, ...) must not leak in
  # plain pkg-config plus a prefix rewrite (the qjs pkgcfg tool fails on gstreamer-1.0's version constraints)
  # the -I of the sysroot include dir is dropped, not rewritten to -idirafter: OpenCV's ffmpeg/tesseract
  # detection takes the bare "-idirafter" token for an include directory. CMAKE_C(XX)_FLAGS carry
  # -idirafter $TERMUX_SYSROOT/include already
  cat >"$bd/termux-pkg-config" <<EOF
#!/bin/sh
PKG_CONFIG_LIBDIR=$TERMUX_SYSROOT/lib/pkgconfig:$TERMUX_SYSROOT/share/pkgconfig
export PKG_CONFIG_LIBDIR
unset PKG_CONFIG_PATH
out=\$(pkg-config "\$@") || exit
printf '%s\n' "\$out" | sed -E 's#$TERMUX_PREFIX#$TERMUX_SYSROOT#g; s#-I$TERMUX_SYSROOT/include( |\$)#\1#g'
EOF
  chmod +x "$bd/termux-pkg-config"
  PKG_CONFIG=$bd/termux-pkg-config
  api=${ANDROID_PLATFORM#android-}
  cross_cxx=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android$api-clang++
  cross_flags="-idirafter $TERMUX_SYSROOT/include -L$TERMUX_SYSROOT/lib"
  c=opencv$major
  target_args=(
    -DCMAKE_TOOLCHAIN_FILE:FILEPATH=$TOOLCHAIN -DANDROID_ABI=$ANDROID_ABI -DANDROID_PLATFORM=$ANDROID_PLATFORM
    -DANDROID_STL=c++_shared -DOPENCV_ENABLE_PKG_CONFIG=ON
    -DCMAKE_FIND_ROOT_PATH=$TERMUX_SYSROOT -DCMAKE_PREFIX_PATH=$TERMUX_SYSROOT
    "-DCMAKE_C_FLAGS=-idirafter $TERMUX_SYSROOT/include" "-DCMAKE_CXX_FLAGS=-idirafter $TERMUX_SYSROOT/include"
    "-DCMAKE_EXE_LINKER_FLAGS=-L$TERMUX_SYSROOT/lib -Wl,-rpath,$TERMUX_PREFIX/lib"
    "-DCMAKE_SHARED_LINKER_FLAGS=-L$TERMUX_SYSROOT/lib -Wl,-rpath,$TERMUX_PREFIX/lib"
    -DOPENCV_BIN_INSTALL_PATH=bin -DOPENCV_LIB_INSTALL_PATH=lib -DOPENCV_LIB_ARCHIVE_INSTALL_PATH=lib
    -DOPENCV_3P_LIB_INSTALL_PATH=lib/$c/3rdparty -DOPENCV_CONFIG_INSTALL_PATH=lib/cmake/$c
    -DOPENCV_INCLUDE_INSTALL_PATH=include/$c -DOPENCV_OTHER_INSTALL_PATH=share/$c
    -DOPENCV_LICENSES_INSTALL_PATH=share/licenses/$c -DOPENCV_TEST_DATA_INSTALL_PATH=share/$c/testdata
    -DOPENCV_SAMPLES_SRC_INSTALL_PATH=share/$c/samples -DOPENCV_SAMPLES_BIN_INSTALL_PATH=bin
    -DOPENCV_TEST_INSTALL_PATH=bin -DOPENCV_DOC_INSTALL_PATH=share/doc/$c
  )
}

# cfg-mingw of cfg.sh: the -posix compilers (the default alternatives may be the win32 thread
# model, whose libstdc++ has no std::thread/std::mutex) and the sysroot of the mingw packages
bo_setup_mingw() {
  h=$mingw_host
  # the PKGBUILD's options: no rpath, no versioned DLL names (libopencv_core.dll), no PCH,
  # no MLAS assembly (it needs MSVC/clang), _POSIX_SOURCE for the mingw headers
  target_args=(-DCMAKE_SKIP_RPATH=ON -DCMAKE_DLL_NAME_WITH_SOVERSION=ON -DOPENCV_DLLVERSION=
    -DENABLE_PRECOMPILED_HEADERS=OFF -DOPENCV_DNN_MLAS_ENABLED=OFF
    "-DCMAKE_C_FLAGS=-D_POSIX_SOURCE -Wno-attributes" "-DCMAKE_CXX_FLAGS=-D_POSIX_SOURCE -Wno-attributes")
  if $native; then
    command -v pacman >/dev/null || { bo_log "no pacman: run the native mingw build in an MSYS2 shell"; return 1; }
    PKG_CONFIG=
    return 0
  fi
  if [ -z "$MINGW_SYSROOT" ]; then
    for d in /usr/$h/sys-root/mingw /usr/$h; do
      [ -d "$d/include" ] && { MINGW_SYSROOT=$d; break; }
    done
  fi
  [ -d "$MINGW_SYSROOT/include" ] || { bo_log "no mingw sysroot for $h (set MINGW_SYSROOT)"; return 1; }
  mw_cc=$h-gcc-posix
  mw_cxx=$h-g++-posix
  command -v "$mw_cc" >/dev/null || mw_cc=$h-gcc
  command -v "$mw_cxx" >/dev/null || mw_cxx=$h-g++
  command -v "$mw_cxx" >/dev/null || { bo_log "no $h-g++ (apt install g++-mingw-w64)"; return 1; }
  cat >"$bd/mingw-toolchain.cmake" <<EOF
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR $arch)
set(CMAKE_C_COMPILER $mw_cc)
set(CMAKE_CXX_COMPILER $mw_cxx)
set(CMAKE_RC_COMPILER $h-windres)
set(CMAKE_FIND_ROOT_PATH $MINGW_SYSROOT)
set(CMAKE_PREFIX_PATH $MINGW_SYSROOT)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
EOF
  TOOLCHAIN=$bd/mingw-toolchain.cmake
  # no pkg-config: the Windows build finds its libraries through the find_package modules
  PKG_CONFIG=
  cross_cxx=$mw_cxx
  cross_flags=
  target_args+=(-DCMAKE_TOOLCHAIN_FILE:FILEPATH=$TOOLCHAIN -DOPENCV_ENABLE_PKG_CONFIG=OFF)
}

# package names (without the mingw-w64-<arch>- prefix) the build needs. min: what the modules of
# BO_MIN_LIST use; full: the PKGBUILD's depends/makedepends minus host tools and the Python/Qt/VTK parts
bo_mingw_pkgs() {
  pkgb=${MINGW_PKGBUILD:-$HOME/Sources/js-engines/mingw-w64-opencv/PKGBUILD}
  list=(zlib libpng libjpeg-turbo libtiff libwebp openjpeg2 jasper openexr freetype harfbuzz eigen3)
  if [ "$PROFILE" = full ] && [ -r "$pkgb" ]; then
    list=($(grep -v '^[[:space:]]*#' "$pkgb" | grep -o '\${MINGW_PACKAGE_PREFIX}-[A-Za-z0-9_+.-]*' |
      sed 's/^[^}]*}-//' | grep -Ev '^(opencv|python-.*|cc|fc|cmake|ninja|qt6-.*|vtk|ogre3d|vulkan-.*|gst-plugins-base|ffmpeg)$' | sort -u))
  fi
  echo "${list[@]}" $MINGW_DEPS
}

# dependencies: pacman in an MSYS2 shell, msys2-get.sh into the cross sysroot
bo_deps() {
  [ "$base" = mingw ] || { bo_log "deps is for the mingw targets"; return 1; }
  [ -n "$NODEPS" ] && return 0
  pk=$(bo_mingw_pkgs)
  if $native; then
    pre=${MINGW_PACKAGE_PREFIX:-mingw-w64-$arch}
    cmd=(pacman -S --needed --noconfirm)
    for n in $pk; do cmd+=("$pre-$n"); done
  else
    g=${MSYS2_GET:-$(command -v msys2-get.sh)}
    [ -x "$g" ] || g=$HOME/Sources/Scripts/sh/msys2-get.sh
    [ -x "$g" ] || { bo_log "no msys2-get.sh (set MSYS2_GET)"; return 1; }
    cmd=("$g" -k -r "$target" $pk)
  fi
  if [ -n "$DRYRUN" ]; then printf '(%q' "${cmd[0]}"; printf ' %q' "${cmd[@]:1}"; echo ')'; return 0; fi
  bo_log "installing dependencies: $pk"
  "${cmd[@]}"
}

# The patches of the PKGBUILD target OpenCV 5.x and some are only for Python/VTK/FFmpeg 9, so: try
# each one with --dry-run and apply only those that fit, on a copy ($builddir/src), never on the
# checkout. Sets sourcedir/EXTRA_MODULES to the copies when at least one patch applies.
bo_mingw_patch() {
  [ "$MINGW_PATCHES" = none ] && return 0
  pdir=$(dirname "${MINGW_PKGBUILD:-$HOME/Sources/js-engines/mingw-w64-opencv/PKGBUILD}")
  [ -d "$pdir" ] || return 0
  # downloads (ONNX Runtime) stay in the original checkout's cache, not in the patched copy
  : ${OPENCV_DOWNLOAD_PATH:=$sourcedir/.cache}
  export OPENCV_DOWNLOAD_PATH
  : ${MINGW_PATCHES:=0001 0002 0003 0004 0005 0008 0015 0102 0104}
  stamp=$builddir/src/.patched
  if [ -f "$stamp" ]; then
    sourcedir=$builddir/src/opencv
    [ -d "$builddir/src/opencv_contrib" ] && EXTRA_MODULES=$builddir/src/opencv_contrib/modules
    return 0
  fi
  ok=
  for n in $MINGW_PATCHES; do
    f=$(ls "$pdir/$n"-*.patch 2>/dev/null | head -n1)
    [ -n "$f" ] || continue
    case $n in 01*) t=${sourcedir}_contrib ;; *) t=$sourcedir ;; esac
    [ -d "$t" ] || continue
    if (cd "$t" && patch -Np1 --dry-run -s -i "$f" >/dev/null 2>&1); then ok="$ok $n"
    else bo_log "patch $n does not apply to $ver, skipped"; fi
  done
  [ -n "$ok" ] || return 0
  [ -n "$DRYRUN" ] && { bo_log "patches that would be applied on a copy:$ok"; return 0; }
  bo_log "copying the sources to $builddir/src and applying:$ok"
  mkdir -p "$builddir/src" || return 1
  rsync -a --delete --exclude .git --exclude .cache --exclude /build "$sourcedir/" "$builddir/src/opencv/" || return 1
  [ -d "${sourcedir}_contrib" ] && { rsync -a --delete --exclude .git "${sourcedir}_contrib/" "$builddir/src/opencv_contrib/" || return 1; }
  for n in $ok; do
    f=$(ls "$pdir/$n"-*.patch | head -n1)
    case $n in 01*) t=$builddir/src/opencv_contrib ;; *) t=$builddir/src/opencv ;; esac
    (cd "$t" && patch -Np1 -s -i "$f") || return 1
  done
  echo "$ok" >"$stamp"
  sourcedir=$builddir/src/opencv
  [ -d "$builddir/src/opencv_contrib" ] && EXTRA_MODULES=$builddir/src/opencv_contrib/modules
  return 0
}

# ----------------------------------------------------------------------------
# configure / build / install

# profile dependent options, one per line
bo_profile_args() {
  case $PROFILE in
  full)
    # the reference build: ~/Sources/opencv/cfg.sh and build/x86_64-linux-gnu/CMakeCache.txt
    if [ "$base" = termux ]; then
      # no gphoto2/OpenGL/VA on Android ("Unexpected option"), and the user needs no gphoto2
      echo -DWITH_{EIGEN,FREETYPE,TBB,TESSERACT}=ON -DWITH_GPHOTO2=OFF
    else
      echo -DWITH_{EIGEN,FREETYPE,GPHOTO2,OPENGL,TBB,TESSERACT,VA,VA_INTEL}=ON
    fi
    echo -DBUILD_TESTS=${TESTS:-OFF} -DBUILD_PERF_TESTS=${TESTS:-OFF}
    case $arch in
    x86_64) echo -DCPU_BASELINE=SSE3 "-DCPU_DISPATCH=SSE4_1;SSE4_2;AVX;FP16;AVX2;AVX_VNNI;AVX512_SKX" ;;
    esac
    echo -DWITH_FFMPEG=ON -DWITH_GTK=ON -DWITH_GSTREAMER=ON -DWITH_QT=OFF
    # WITH_V4L is not an option on the Android toolchain ("Unexpected option")
    [ "$base" != termux ] && echo -DWITH_V4L=ON
    # the Pi's TBB 2020.3 headers (tbb/task.h: kind_type(bound+1) out of the enum's range) are a hard error for
    # clang >= 16 and no warning flag changes that: the clang cross build uses OpenCV's pthreads backend instead
    [ "$base" = pi ] && ! $native && echo -DWITH_TBB=OFF
    $native && [ "$base" != mingw ] && cuda_opencv
    ;;
  min)
    echo -DBUILD_LIST="${BUILD_LIST:-$BO_MIN_LIST}"
    echo -DBUILD_TESTS=OFF -DBUILD_PERF_TESTS=OFF -DBUILD_DOCS=OFF -DBUILD_EXAMPLES=OFF
    echo -DBUILD_JAVA=OFF -DBUILD_opencv_java=OFF -DBUILD_opencv_java_bindings_generator=OFF
    echo -DBUILD_opencv_python2=OFF -DBUILD_opencv_python3=OFF -DBUILD_opencv_python_bindings_generator=OFF
    echo -DBUILD_opencv_apps=OFF -DBUILD_opencv_js=OFF
    echo -DWITH_CUDA=OFF -DWITH_EIGEN=ON -DWITH_FREETYPE=ON
    echo -DWITH_{GPHOTO2,OPENGL,TBB,TESSERACT,VA,VA_INTEL,GSTREAMER,QT}=OFF
    ;;
  *) bo_log "PROFILE must be full or min"; return 1 ;;
  esac
  # Termux, both profiles: the sysroot's cmake package configs name device paths that do not exist on the host
  # (libavif-config.cmake aborts the configure), so no AVIF. The binding generators are off because the
  # configure dies in OpenCVBindingsPreprocessorDefinitions.cmake:22-24 (ocv_add_definition gets an empty
  # value: with Termux's Eigen the EIGEN_*_VERSION variables come out empty, "Eigen: YES (ver ..)"; upstream
  # sets them only from the Eigen3 version variables of older config files), and the Android projects
  # (samples/android/15-puzzle, add_android_project) are not wanted either
  if [ "$base" = termux ]; then
    # no FFmpeg: Termux ships FFmpeg 9 (avcodec 63), which dropped AVCodec::pix_fmts and ::supported_framerates
    # that videoio's cap_ffmpeg_hw.hpp / cap_ffmpeg_impl.hpp still use; GStreamer is the video backend.
    # Revisit when OpenCV supports it or Termux offers an older ffmpeg. (The Pi's bullseye ffmpeg is fine.)
    echo -DWITH_FFMPEG=OFF
    # no MediaNDK and no NDK camera either: videoio links AMEDIAFORMAT_KEY_* which libmediandk exports from
    # API 28 only, and ANDROID_PLATFORM is android-24; the camera backend needs AImageReader from libmediandk
    # without linking it (undefined symbols at link time). Use ANDROID_PLATFORM=android-28 to get them back.
    echo -DWITH_ANDROID_MEDIANDK=OFF -DWITH_ANDROID_NATIVE_CAMERA=OFF
    echo -DWITH_GTK=OFF -DWITH_AVIF=OFF -DBUILD_ANDROID_PROJECTS=OFF -DBUILD_ANDROID_EXAMPLES=OFF -DBUILD_ANDROID_SERVICE=OFF
    echo -DBUILD_JAVA=OFF -DBUILD_opencv_java=OFF -DBUILD_opencv_java_bindings_generator=OFF
    echo -DBUILD_opencv_python2=OFF -DBUILD_opencv_python3=OFF -DBUILD_opencv_python_bindings_generator=OFF
    echo -DBUILD_opencv_js=OFF -DBUILD_opencv_js_bindings_generator=OFF
    echo -DBUILD_opencv_objc=OFF -DBUILD_opencv_objc_bindings_generator=OFF -DBUILD_opencv_apps=OFF
  fi
  # the Pi, both profiles: its system libavif is 0.8.4, too old for grfmt_avif.cpp (avifDecoder::diag and
  # strictFlags need a newer one), so no AVIF; in the cross build its OpenJPEG cmake config names files that
  # are not in the sysroot copy (opj_decompress, libopenjpip), the package is half found and openjpeg.h is not
  # on the include path, so OpenCV builds its bundled OpenJPEG
  if [ "$base" = pi ]; then
    echo -DWITH_AVIF=OFF
    $native || echo -DBUILD_OPENJPEG=ON
  fi
  # bullseye: binaries meant for hosts with a newer glibc AND other library versions (Ubuntu/Mint 22.04,
  # 24.04, ...), so nothing from the sysroot that OpenCV can build itself: the sonames of libtiff, libwebp,
  # OpenEXR, TBB, FFmpeg differ between those releases. OPENCV_FORCE_3RDPARTY_BUILD builds zlib, PNG, JPEG,
  # TIFF, WebP, OpenJPEG, OpenEXR, ITT from the bundled sources (static, inside libopencv_*); no TBB
  # (pthreads backend). What stays a system library has a stable soname: GTK 3 and its glib/cairo/pango
  # chain, FreeType/HarfBuzz, libstdc++/libc. FFmpeg cannot be built by OpenCV (libavcodec.so.58 here,
  # .so.60 on Ubuntu 24.04): off, FFMPEG=1 opts in and then libav* must be shipped next to OpenCV
  if [ "$base" = bullseye ]; then
    echo -DOPENCV_FORCE_3RDPARTY_BUILD=ON -DBUILD_{ZLIB,PNG,JPEG,TIFF,WEBP,OPENJPEG,OPENEXR,ITT}=ON
    echo -DWITH_{TBB,AVIF,GSTREAMER,OPENGL,VA,VA_INTEL,GPHOTO2,TESSERACT,QT}=OFF
    echo -DWITH_{GTK,V4L}=ON -DWITH_GTK_2_X=OFF -DWITH_FFMPEG=$([ -n "$FFMPEG" ] && echo ON || echo OFF)
    [ -e "$BULLSEYE_SYSROOT/usr/lib/x86_64-linux-gnu/pkgconfig/gtk+-3.0.pc" ] ||
      bo_log "WARNING: no gtk+-3.0.pc in $BULLSEYE_SYSROOT: highgui gets no window backend (chroot apt-get install libgtk-3-dev)"
    # the bundled libjpeg-turbo assembles its SIMD code with NASM >= 2.10 (see mingw below)
    nv=$(nasm -v 2>/dev/null | sed -n 's/^NASM version \([0-9][0-9.]*\).*/\1/p')
    if [ -z "$nv" ] || [ "$(printf '2.10\n%s\n' "$nv" | sort -V | head -n1)" != 2.10 ]; then
      bo_log "nasm ${nv:-not found}: too old, libjpeg-turbo SIMD off"
      echo -DENABLE_LIBJPEG_TURBO_SIMD=OFF
    fi
  fi
  # Windows: no V4L/GTK/GStreamer/VA/gphoto2/TBB, no FFmpeg (videoio uses MSMF/DSHOW), no
  # Python/Java/apps (host tools, or they need the Windows ones)
  if [ "$base" = mingw ]; then
    # the bundled libjpeg-turbo assembles its SIMD code with NASM (win64/win32 output format, NASM >= 2.x):
    # an old nasm first in PATH (/usr/local/bin/nasm -> /opt/diet is 0.98) fails with "unrecognised output
    # format `win64'", so no SIMD when the nasm found is too old or missing
    nv=$(nasm -v 2>/dev/null | sed -n 's/^NASM version \([0-9][0-9.]*\).*/\1/p')
    if [ -z "$nv" ] || [ "$(printf '2.10\n%s\n' "$nv" | sort -V | head -n1)" != 2.10 ]; then
      bo_log "nasm ${nv:-not found}: too old for win64/win32 objects, libjpeg-turbo SIMD off"
      echo -DENABLE_LIBJPEG_TURBO_SIMD=OFF
    fi
    echo -DWITH_{GTK,V4L,GSTREAMER,VA,VA_INTEL,GPHOTO2,TBB,FFMPEG,CUDA,QT,TESSERACT}=OFF
    echo -DBUILD_opencv_python2=OFF -DBUILD_opencv_python3=OFF -DBUILD_opencv_python_bindings_generator=OFF
    echo -DBUILD_JAVA=OFF -DBUILD_opencv_java=OFF -DBUILD_opencv_java_bindings_generator=OFF
    echo -DBUILD_opencv_js=OFF -DBUILD_opencv_apps=OFF -DBUILD_opencv_world=OFF
  fi
  # Android NDK app: nothing from a sysroot (no Eigen/FreeType/FFmpeg/GStreamer), no Java/Android
  # projects. MediaNDK (video file decode/encode) and the NDK camera are on (API 28, see
  # bo_setup_android; below API 28 libmediandk lacks AMEDIAFORMAT_KEY_*, below 24 there is no camera2ndk).
  # The bundled 3rdparty libs are used (the Android default), ONNX Runtime only for arm64-v8a
  if [ "$base" = android ]; then
    echo -DWITH_{EIGEN,FREETYPE,FFMPEG,GSTREAMER,GTK,QT,TBB,TESSERACT,AVIF,CUDA}=OFF
    echo -DWITH_ANDROID_MEDIANDK=ON -DWITH_ANDROID_NATIVE_CAMERA=ON
    echo -DBUILD_ANDROID_PROJECTS=OFF -DBUILD_ANDROID_EXAMPLES=OFF -DBUILD_ANDROID_SERVICE=OFF
    echo -DBUILD_opencv_objc=OFF -DBUILD_opencv_objc_bindings_generator=OFF
    echo -DBUILD_opencv_js_bindings_generator=OFF
  fi
  # ONNX Runtime for cv::dnn ENGINE_ORT (MobileSAM), all targets that have a package
  bo_ort_args
}

configure_opencv() {
  if [ -z "$target" ]; then
    # old interface: configure_opencv [cmake args] with the environment variables
    : ${CC=cc}
    : ${host=$($CC -dumpmachine)}
    download_opencv || return 1
    : ${builddir=$sourcedir/build/$host}
    : ${PROFILE:=full}
    : ${TYPE:=Release}
    : ${arch=$(uname -m)}
    native=true
    base=host
  fi
  bo_pick_cmake || return 1
  if [ "$base" = mingw ]; then
    bo_deps || return 1
    mkdir -p "$builddir"
    bo_mingw_patch || return 1
  fi
  prepare_opencv
  fetch_onnxruntime || return 1

  bo_log "cmake $CMAKE, profile $PROFILE, type $TYPE, prefix $prefix, sources $sourcedir"
  args=(
    "${target_args[@]}"
    -DCMAKE_VERBOSE_MAKEFILE:BOOL=${VERBOSE-OFF}
    -DCMAKE_BUILD_TYPE="$TYPE"
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
    ${prefix:+-DCMAKE_INSTALL_PREFIX="$prefix"}
    -DBUILD_SHARED_LIBS=${SHARED:-ON}
    -DENABLE_CCACHE=$(command -v ccache >/dev/null && echo ON || echo OFF)
    ${PKG_CONFIG:+-DPKG_CONFIG_EXECUTABLE="$PKG_CONFIG"}
    ${EXTRA_MODULES:+-DOPENCV_EXTRA_MODULES_PATH="$EXTRA_MODULES"}
    -DOPENCV_GENERATE_PKGCONFIG=ON
    -DOPENCV_ENABLE_NONFREE=ON
  )
  # compilers: only natively, a cross toolchain file sets its own
  if $native; then
    [ -n "$CC" ] && args+=("-DCMAKE_C_COMPILER=$CC")
    [ -n "$CXX" ] && args+=("-DCMAKE_CXX_COMPILER=$CXX")
  fi
  # native toolchain override from the old interface
  [ -z "$target" ] && [ -n "$TOOLCHAIN" ] && args+=("-DCMAKE_TOOLCHAIN_FILE:FILEPATH=$TOOLCHAIN")
  while read -r -a words; do args+=("${words[@]}"); done < <(bo_profile_args)
  # user options last, so they override the profile
  [ -n "$CMAKE_ARGS" ] && { read -r -a words <<<"$CMAKE_ARGS"; args+=("${words[@]}"); }

  if [ -n "$DRYRUN" ]; then
    printf '(cd %s && %s %s' "$builddir" "$CMAKE" "$relsrcdir"
    printf ' %q' "${args[@]}" "$@"
    echo ')'
    return 0
  fi

  # the exit status of a pipeline is tee's: look at cmake's, and at the end of the log
  (cd "$builddir" && "$CMAKE" "$relsrcdir" "${args[@]}" "$@") 2>&1 | tee "$builddir/cmake.log"
  rc=${PIPESTATUS[0]}
  if [ "$rc" != 0 ] || ! grep -q '^-- Configuring done' "$builddir/cmake.log" || grep -q 'Configuring incomplete' "$builddir/cmake.log"; then
    bo_log "configure FAILED (cmake rc=$rc), see $builddir/cmake.log"
    return 1
  fi
  sed -n '/^--   OpenCV modules:/,/^--   Disabled by dependency/p' "$builddir/cmake.log" >"$builddir/to-be-built.txt"
  cat "$builddir/to-be-built.txt"
}

build_opencv() {
  [ -z "$target" ] && { configure_opencv "$@" || return 1; set --; }
  bo_pick_cmake || return 1
  bo_jobs
  tgt=
  for t in $TARGETS; do tgt="$tgt --target $t"; done
  bo_log "building with -j$JOBS${TARGETS:+ ($TARGETS)}"
  "$CMAKE" --build "$builddir" -j"$JOBS" $tgt 2>&1 | tee "$builddir/build.log"
  rc=${PIPESTATUS[0]}
  [ "$rc" = 0 ] || bo_log "build FAILED (rc=$rc), see $builddir/build.log"
  return "$rc"
}

# Windows runtime: copy next to opencv's DLLs everything they need at run time that Windows does not
# have itself: the mingw runtime (libstdc++, libgcc, libwinpthread), the DLLs of the dependency
# packages (freetype, harfbuzz, png, ...) and ONNX Runtime. Found by walking the import tables
# (objdump -p) of every DLL, starting from the OpenCV ones; DLLs found in none of the search dirs are
# system DLLs (kernel32, msvcrt, ...) and left alone.
bo_mingw_runtime() {
  [ "$base" = mingw ] || { bo_log "runtime is for the mingw targets"; return 1; }
  h=$mingw_host
  bin=$(dirname "$(find "$stage_prefix" -name 'libopencv_core*.dll' 2>/dev/null | head -n1)")
  [ -d "$bin" ] && [ "$bin" != . ] || { bo_log "no OpenCV DLLs under $stage_prefix (step install)"; return 1; }
  if $native; then od=objdump; else od=$h-objdump; fi
  dirs=()
  if $native; then dirs+=("${MINGW_PREFIX:-/mingw64}/bin")
  else
    dirs+=("$MINGW_SYSROOT/bin")
    cxx=$h-g++-posix
    command -v "$cxx" >/dev/null || cxx=$h-g++
    for lib in libstdc++-6.dll libgcc_s_seh-1.dll libgcc_s_dw2-1.dll libwinpthread-1.dll libgomp-1.dll; do
      f=$("$cxx" -print-file-name=$lib)
      [ -e "$f" ] && dirs+=("$(dirname "$f")")
    done
    [ -d /usr/$h/lib ] && dirs+=(/usr/$h/lib)
  fi
  ort=$(ls -d "${OPENCV_DOWNLOAD_PATH:-$sourcedir/.cache}"/onnxruntime/onnxruntime-win-x64-*/lib 2>/dev/null | tail -n1)
  [ -n "$ort" ] && [ "$arch" = x86_64 ] && dirs+=("$ort")
  [ -n "$DRYRUN" ] && { echo "(copy the runtime DLLs of $bin from: ${dirs[*]})"; return 0; }
  queue=("$bin"/*.dll)
  seen=" "
  n=0
  while [ ${#queue[@]} -gt 0 ]; do
    f=${queue[0]}
    queue=("${queue[@]:1}")
    for d in $("$od" -p "$f" 2>/dev/null | sed -n 's/^[[:space:]]*DLL Name: //p'); do
      case $seen in *" ${d,,} "*) continue ;; esac
      seen="$seen${d,,} "
      [ -e "$bin/$d" ] && { queue+=("$bin/$d"); continue; }
      for dd in "${dirs[@]}"; do
        [ -e "$dd/$d" ] || continue
        cp -L "$dd/$d" "$bin/" && { queue+=("$bin/$d"); n=$((n + 1)); }
        break
      done
    done
  done
  # ORT is loaded by name at run time, not imported: copy it explicitly
  if [ -n "$ort" ] && [ "$arch" = x86_64 ]; then
    cp -L "$ort"/onnxruntime*.dll "$bin/" && n=$((n + 1))
  fi
  bo_log "runtime: $n DLLs copied to $bin"
}

# a populated prefix is never installed over: FORCE=1 to do it anyway
bo_install() {
  bo_pick_cmake || return 1
  dest=$stage_prefix
  if [ -n "$(ls -A "$dest" 2>/dev/null)" ] && [ -z "$FORCE" ]; then
    bo_log "$dest exists and is not empty, not installing over it (FORCE=1 to do it)"
    return 1
  fi
  if $native; then
    "$CMAKE" --install "$builddir" 2>&1 | tail -n 3
  else
    DESTDIR=$STAGE "$CMAKE" --install "$builddir" 2>&1 | tail -n 3
  fi
  [ "${PIPESTATUS[0]}" = 0 ] || return 1
  [ "$base" = mingw ] && [ -z "$NORUNTIME" ] && bo_mingw_runtime
  bo_ort_soname
  return 0
}

# OpenCV installs ONNX Runtime as plain libonnxruntime.so, but libopencv_dnn is linked against its SONAME
# (libonnxruntime.so.1): without a symlink under that name the loader reports it "not found"
bo_ort_soname() {
  l=$stage_prefix/lib/libonnxruntime.so
  [ -f "$l" ] && [ ! -L "$l" ] || return 0
  sn=$(readelf -d "$l" 2>/dev/null | sed -n 's/.*SONAME.*\[\(.*\)\]/\1/p')
  [ -n "$sn" ] && [ "$sn" != libonnxruntime.so ] && [ ! -e "$stage_prefix/lib/$sn" ] || return 0
  ln -s libonnxruntime.so "$stage_prefix/lib/$sn" && bo_log "lib/$sn -> libonnxruntime.so (SONAME)"
}

# where the result is and what to give qjs-opencv
bo_where() {
  d=$(ls -d "$stage_prefix"/lib/cmake/opencv* "$stage_prefix"/lib64/cmake/opencv* "$stage_prefix"/sdk/native/jni 2>/dev/null | head -n1)
  # Windows layout: OpenCVConfig.cmake in the prefix root, libs in <x64|x86>/mingw/{lib,bin}
  [ -z "$d" ] && [ -e "$stage_prefix/OpenCVConfig.cmake" ] && d=$stage_prefix
  echo "target:       $target ($arch${osname}, opencv $ver, profile $PROFILE)"
  echo "build dir:    $builddir"
  echo "prefix:       $prefix  (on the device)"
  $native || echo "staging:      $STAGE   (DESTDIR of the cross install)"
  echo "OPENCV_PREFIX=$stage_prefix"
  echo "OpenCV_DIR=${d:-$stage_prefix/lib/cmake/opencv$major  (not installed yet)}"
}

# copy the staged tree to the device
bo_deploy() {
  $native && { bo_log "deploy is for the cross targets"; return 1; }
  [ "$base" = android ] && { bo_log "no deploy for android: the app takes $stage_prefix/sdk/native/jni as OpenCV_DIR"; return 1; }
  [ "$base" = bullseye ] && { bo_log "no deploy for bullseye: package $stage_prefix"; return 1; }
  [ "$base" = mingw ] && { bo_log "no deploy for mingw: copy $stage_prefix to the Windows machine"; return 1; }
  [ -d "$stage_prefix" ] || { bo_log "nothing staged at $stage_prefix (step install)"; return 1; }
  case $base in
  pi)
    : ${PI_HOST:=pi@192.168.178.63}
    : ${PI_DEPLOY:=ci-work/deploy/opencv-$ver-aarch64}   # home relative, the site's work dir
    ssh -o BatchMode=yes -o ConnectTimeout=10 "$PI_HOST" "[ -z \"\$(ls -A $PI_DEPLOY 2>/dev/null)\" ] || [ -n '$FORCE' ] || { echo '$PI_DEPLOY exists, FORCE=1 to overwrite' 1>&2; exit 1; }; mkdir -p $PI_DEPLOY" || return 1
    rsync -a -e 'ssh -o BatchMode=yes -o ConnectTimeout=10' "$stage_prefix/" "$PI_HOST:$PI_DEPLOY/"
    bo_log "deployed to $PI_HOST:~/$PI_DEPLOY (run with LD_LIBRARY_PATH=~/$PI_DEPLOY/lib; move to $prefix with sudo to make it final)"
    ;;
  termux)
    : ${TERMUX_HOST:=termux}
    ssh -o BatchMode=yes -o ConnectTimeout=10 "$TERMUX_HOST" "[ -z \"\$(ls -A $prefix 2>/dev/null)\" ] || [ -n '$FORCE' ] || { echo '$prefix exists, FORCE=1 to overwrite' 1>&2; exit 1; }; mkdir -p $prefix" || return 1
    (cd "$stage_prefix" && tar c .) | ssh -o BatchMode=yes -o ConnectTimeout=10 "$TERMUX_HOST" "tar x -C $prefix"
    bo_log "deployed to $TERMUX_HOST:$prefix"
    ;;
  esac
}

# a tiny program built with the cross compiler, copied to the device and run there
bo_smoke() {
  $native && { bo_log "smoke is for the cross targets"; return 1; }
  [ "$base" = android ] && { bo_log "no smoke for android: link it into the app"; return 1; }
  [ "$base" = mingw ] && { bo_smoke_mingw; return; }
  [ -d "$stage_prefix/lib" ] || { bo_log "nothing staged at $stage_prefix"; return 1; }
  inc=$(ls -d "$stage_prefix"/include/opencv* | head -n1)
  cat >"$builddir/version.cpp" <<'EOF'
#include <opencv2/core.hpp>
#include <iostream>
int main() { std::cout << "opencv " << cv::getVersionString() << std::endl; return 0; }
EOF
  "$cross_cxx" $cross_flags -std=c++17 -O1 -I"$inc" "$builddir/version.cpp" -o "$builddir/version-$target" \
    -L"$stage_prefix/lib" -lopencv_core -Wl,-rpath-link,"$stage_prefix/lib" || return 1
  file "$builddir/version-$target" | cut -c1-150
  case $base in
  bullseye)
    # runs here: the host's glibc is newer than the one built against
    LD_LIBRARY_PATH=$stage_prefix/lib "$builddir/version-$target"
    ;;
  pi)
    : ${PI_HOST:=pi@192.168.178.63}
    : ${PI_DEPLOY:=ci-work/deploy/opencv-$ver-aarch64}
    scp -q -o BatchMode=yes -o ConnectTimeout=10 "$builddir/version-$target" "$PI_HOST:ci-work/version-$target"
    ssh -o BatchMode=yes -o ConnectTimeout=10 "$PI_HOST" "LD_LIBRARY_PATH=\$HOME/$PI_DEPLOY/lib timeout 30 \$HOME/ci-work/version-$target"
    ;;
  termux)
    : ${TERMUX_HOST:=termux}
    scp -q -o BatchMode=yes -o ConnectTimeout=10 "$builddir/version-$target" "$TERMUX_HOST:version-$target"
    ssh -o BatchMode=yes -o ConnectTimeout=10 "$TERMUX_HOST" "LD_LIBRARY_PATH=$prefix/lib:$TERMUX_PREFIX/lib timeout 30 ./version-$target"
    ;;
  esac
}

# mingw: the import library is libopencv_core<ver>.dll.a (version suffix), the DLL sits in bin/
bo_smoke_mingw() {
  inc=$(ls -d "$stage_prefix"/include/opencv* 2>/dev/null | head -n1)
  imp=$(find "$stage_prefix" -name 'libopencv_core*.dll.a' 2>/dev/null | head -n1)
  dll=$(find "$stage_prefix" -name 'libopencv_core*.dll' 2>/dev/null | head -n1)
  [ -n "$inc" ] && [ -n "$imp" ] && [ -n "$dll" ] || { bo_log "nothing staged at $stage_prefix (step install)"; return 1; }
  cat >"$builddir/version.cpp" <<'EOF'
#include <opencv2/core.hpp>
#include <iostream>
int main() { std::cout << "opencv " << cv::getVersionString() << std::endl; return 0; }
EOF
  exe=$builddir/version-$target.exe
  "$cross_cxx" -std=c++17 -O1 -I"$inc" "$builddir/version.cpp" -o "$exe" "$imp" || return 1
  file "$exe" | cut -c1-150
  if command -v wine >/dev/null; then
    # the mingw runtime DLLs (libstdc++, libgcc, winpthread) live next to the compiler
    rt=$(dirname "$("$cross_cxx" -print-file-name=libstdc++-6.dll)")
    WINEDEBUG=-all WINEPATH="$(winepath -w "$(dirname "$dll")");$(winepath -w "$rt")" timeout 60 wine "$exe"
  else
    bo_log "no wine: $exe built, not run (needs the DLLs in $(dirname "$dll"))"
  fi
}

bo_main() {
  DRYRUN=
  [ "$1" = -n ] && { DRYRUN=1; shift; }
  [ -n "$1" ] || { sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'; return 2; }
  bo_setup_target "$1" || return 1
  shift
  [ $# -gt 0 ] || set -- configure
  for step in "$@"; do
    case $step in
    configure) configure_opencv ;;
    deps) bo_deps ;;
    runtime) bo_mingw_runtime ;;
    build) build_opencv ;;
    install) bo_install ;;
    deploy) bo_deploy ;;
    smoke) bo_smoke ;;
    where) bo_where ;;
    *) bo_log "unknown step '$step'"; return 2 ;;
    esac || return 1
  done
}

# run only when executed, not when sourced
case ${0##*/} in
build-opencv.sh) bo_main "$@"; exit $? ;;
esac
