# build-opencv.sh: bullseye target and OpenCV 5.1.0

## Outcome
`build-opencv.sh` cross-builds OpenCV for x86_64 against the Debian bullseye
sysroot in /opt/debian-bullseye (glibc 2.31), so the binaries run on newer
Ubuntu/Mint hosts. Every target builds OpenCV 5.1.0 by default.

## Acceptance checks
- `build-opencv.sh -n bullseye` prints a cmake command with the sysroot toolchain, bundled 3rdparty libs and 5.1.0 sources — manual `#dry-run`
- A bullseye configure, build, install and smoke run succeeds and the staged libs need only GTK-chain, FreeType, HarfBuzz, libc and libstdc++ system libraries — manual `#full-build`

## Approach
New `bullseye` target modeled on `pi-cross`: clang + lld, `--sysroot` and
`--gcc-install-dir` of the sysroot's GCC 10, pkg-config wrapper confined to the
sysroot. Profile `min` plus OPENCV_FORCE_3RDPARTY_BUILD so TIFF, WebP, OpenEXR,
PNG, JPEG, zlib come from OpenCV's sources. Default `version` is 5.1.0.

## Decisions
- Bundle every library OpenCV can build itself: sonames of libtiff, libwebp, OpenEXR, TBB and FFmpeg differ between Ubuntu/Mint releases.
- GTK 3 stays a system library (stable soname); TBB off (pthreads backend).
- FFmpeg off by default (cannot be built by OpenCV, libavcodec.so.58 vs .so.60); `FFMPEG=1` opts in.
- The host target no longer prefers ~/Sources/opencv, so the default is always ../opencv-$version.
- Install with prefix=/opt/opencv-5.1.0-x86_64 and STAGE=/opt/debian-bullseye, not a sysroot path as prefix.
- ONNX Runtime ships as libonnxruntime.so with SONAME .so.1; bo_install adds the symlink so libopencv_dnn resolves it.
- A sourcedir given by the caller also hosts the default build dir: <sourcedir>/build/opencv-<ver>-<target> (the person asked).

## Tasks
### Build
- [x] bullseye target in build-opencv.sh `#bullseye-target`
- [x] Bundled 3rdparty profile for bullseye `#bundled-libs`
- [x] Default version 5.1.0 for all targets `#default-510`
- [x] Commit and push e2a8ff5 `#commit`
- [x] Default build dir under a given sourcedir `#builddir-under-source`
- [x] Keep the mingw patched source copy from recursing into <sourcedir>/build (rsync --exclude /build), commit 440c4bd `#mingw-rsync-exclude`
- [x] Configure all ten opencv-5.1.0-* build dirs under ~/Sources/opencv/build (host, bullseye, pi, termux, android, mingw64/32), configure only `#reconfigure-builddirs`
### Test
- [x] Dry run of host and bullseye `#dry-run-task`
- [x] Full bullseye configure, build, install, smoke `#full-build-task`
- [x] NEEDED check of the installed libs: only libc, libstdc++, GTK 3 chain, FreeType, HarfBuzz `#needed-check`
- [x] Install the ONNX Runtime SONAME symlink (libonnxruntime.so.1) `#ort-soname`
