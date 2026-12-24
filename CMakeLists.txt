cmake_minimum_required(VERSION 3.5)

project(qjs-opencv VERSION 0.9 LANGUAGES C CXX)

message("Building project [1;31m${PROJECT_NAME}[0m")

set(DISABLE_WERROR TRUE CACHE BOOL "Disable -Werror flag" FORCE)

set(CMAKE_BUILD_TYPE "Debug" CACHE STRING "build type")

if(CACHE{CMAKE_BUILD_TYPE})
  set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Debug Release MinSizeRel
                                               RelWithDebInfo)
endif(CACHE{CMAKE_BUILD_TYPE})

if(NOT CMAKE_BUILD_TYPE OR CMAKE_BUILD_TYPE STREQUAL "")
  set(CMAKE_BUILD_TYPE "Debug")
endif(NOT CMAKE_BUILD_TYPE OR CMAKE_BUILD_TYPE STREQUAL "")

if(WIN32)
  set(LIBWS2_32 ws2_32)
else(WIN32)

endif(WIN32)

include(FindThreads)
if(NOT PKG_CONFIG_FOUND)
  include(FindPkgConfig)
endif(NOT PKG_CONFIG_FOUND)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/MoreFunctions.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/CheckFlags.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/UseMultiArch.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Functions.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Compat.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/FindQuickJS.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/FindOpenCV.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/QuickJSModule.cmake)
quickjs_module_options()

if(UNIX AND NOT APPLE)
  include(GNUInstallDirs)
elseif(NOT DEFINED CMAKE_INSTALL_LIBDIR)
  set(CMAKE_INSTALL_LIBDIR ""
      CACHE PATH "Specify the output directory for libraries (default is lib)")
endif()

message(STATUS "Finding QuickJS...")

find_quickjs()
configure_quickjs()

pkg_search_module(PNG libpng16)
#pkg_get_variable(PNG_INCLUDE_DIR "${PNG_MODULE_NAME}" includedir)
#dump(PNG_MODULE_NAME PNG_INCLUDE_DIRS)

if(ENABLE_CCACHE)
  include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/CCache.cmake)
  enable_ccache()
endif(ENABLE_CCACHE)

check_size("long" SIZEOF_LONG)
check_size("long long" SIZEOF_LONG_LONG)
check_size("size_t" SIZEOF_SIZE_T)

include(CheckFunctionExists)

check_function_def(strerror_s)
if(HAVE_STRERROR_S)
  add_definitions(-D__STDC_LIB_EXT1__)
endif(HAVE_STRERROR_S)

if(NOT POSITION_INDEPENDENT_CODE)
  set(POSITION_INDEPENDENT_CODE ON)
endif(NOT POSITION_INDEPENDENT_CODE)

message("Thread library: ${CMAKE_THREAD_LIBS_INIT}")
if(CMAKE_THREAD_LIBS_INIT)
  set(LIBPTHREAD ${CMAKE_THREAD_LIBS_INIT})
endif(CMAKE_THREAD_LIBS_INIT)

check_library_exists(m atan2 /usr/lib HAVE_LIBM)
if(HAVE_LIBM)
  set(LIBM m)
  # message("Found math library: ${LIBM}")
endif(HAVE_LIBM)

check_library_exists(dl dlopen /usr/lib HAVE_LIBDL)
if(HAVE_LIBDL)
  set(LIBDL dl)
  # message("Found dlfcn library: ${LIBDL}")
endif(HAVE_LIBDL)

check_library_exists(json-cpp ZN4YAML6detail9node_data9reset_mapEv /usr
                     JSON_CPP)

check_include_def(X11/X.h)
check_library_exists(X11 XOpenDisplay /usr/lib HAVE_LIBX11)

if(HAVE_LIBX11 AND HAVE_X11_X_H)
  set(HAVE_X11 TRUE)
  add_definitions(-DHAVE_X11)
endif(HAVE_LIBX11 AND HAVE_X11_X_H)

find_opencv()

#dump(OPENCV_LIBDIR OPENCV_INCLUDE_DIRS)

link_directories(${OPENCV_LIBDIR})

#set(CMAKE_INSTALL_RPATH "${OPENCV_LIB_DIR}" CACHE PATH "Build with install rpath" FORCE)
set(CMAKE_INSTALL_RPATH "${OPENCV_LIBDIR}")

include_directories(include ${OPENCV_INCLUDE_DIRS} ${CMAKE_CURRENT_SOURCE_DIR}
                    lsd/include)

include(CheckIncludeFileCXX)
include(CheckCXXSourceCompiles)

set(CMAKE_REQUIRED_INCLUDES "${OPENCV_INCLUDE_DIRS}")
check_include_file_cxx(opencv2/freetype.hpp HAVE_OPENCV2_FREETYPE_HPP)
#check_library_exists(opencv_freetype _ZN2cv8freetype13FreeType2ImplC1Ev "${OPENCV_PREFIX}" OPENCV_FREETYPE)

# OpenCV's own opencv2/opencv_modules.hpp (pulled in transitively by
# opencv2/core/base.hpp, hence by opencv2/core.hpp) is generated at OpenCV's
# own build time and #defines HAVE_OPENCV_<MODULE> for every module that
# build actually included - starting from some OpenCV 5.x builds, that now
# covers contrib modules too, including HAVE_OPENCV_FREETYPE, whereas
# OpenCV 4.x's opencv_modules.hpp never defined it. Check whether OpenCV's
# own headers already provide it before we do, so we don't hand -D the same
# macro a second time on OpenCV 5 (a harmless but noisy "redefinition of
# HAVE_OPENCV_FREETYPE" warning on every translation unit that includes
# opencv2/core.hpp after js_draw.cpp's own #ifdef guard).
check_cxx_source_compiles("
#include <opencv2/core.hpp>
#ifndef HAVE_OPENCV_FREETYPE
#error HAVE_OPENCV_FREETYPE not defined by OpenCV's own headers
#endif
int main() { return 0; }
" OPENCV_HEADERS_DEFINE_HAVE_OPENCV_FREETYPE)

if(HAVE_OPENCV2_FREETYPE_HPP)
  set(OPENCV_FREETYPE TRUE)
endif(HAVE_OPENCV2_FREETYPE_HPP)

if(HAVE_OPENCV2_FREETYPE_HPP AND OPENCV_FREETYPE)
  if(NOT OPENCV_HEADERS_DEFINE_HAVE_OPENCV_FREETYPE)
    add_definitions(-DHAVE_OPENCV_FREETYPE)
  endif(NOT OPENCV_HEADERS_DEFINE_HAVE_OPENCV_FREETYPE)
  set(OPENCV_FREETYPE_LIBRARY opencv_freetype)

  # cv::freetype::FreeType2::putText()/getTextSize() (the library set above)
  # doesn't rasterize bitmap-strike (embedded fixed-size, non-scalable)
  # glyphs correctly - see BUGS:
  # opencv-freetype-bitmap-strike-glyphs-not-rasterized. js_draw.cpp works
  # around that by loading such fonts a second time through raw FreeType2
  # itself and blitting their glyph bitmaps directly, bypassing
  # cv::freetype entirely for that case (scalable fonts still go through
  # cv::freetype as before - that path works correctly). find_package(Freetype)
  # is CMake's own module, independent of whatever copy of libfreetype
  # OpenCV's own freetype module happens to be linked against.
  find_package(Freetype)

  if(FREETYPE_FOUND)
    include_directories(${FREETYPE_INCLUDE_DIRS})
    list(APPEND opencv_LIBRARIES ${FREETYPE_LIBRARIES})
    add_definitions(-DHAVE_RAW_FREETYPE2)
  endif(FREETYPE_FOUND)
else(HAVE_OPENCV2_FREETYPE_HPP AND OPENCV_FREETYPE)

  dump(HAVE_OPENCV2_FREETYPE_HPP OPENCV_FREETYPE OPENCV_PREFIX)

  set(OPENCV_FREETYPE_LIBRARY)
endif(HAVE_OPENCV2_FREETYPE_HPP AND OPENCV_FREETYPE)

option(USE_FEATURE2D "Use feature2d" ON)
option(USE_BARCODE "Use barcode" ON)

if(USE_FEATURE2D)
  add_definitions(-DUSE_FEATURE2D=1)
  set(OPENCV_XFEATURES2D_LIBRARY opencv_xfeatures2d
      CACHE STRING "x features 2d library")
  set(FEATURE2D_SOURCE js_feature2d.cpp)

  check_include_file_cxx(opencv2/xfeatures2d.hpp HAVE_OPENCV2_XFEATURES2D_HPP)
  #dump(HAVE_OPENCV2_XFEATURES2D_HPP)
  if(HAVE_OPENCV2_XFEATURES2D_HPP)
    add_definitions(-DHAVE_OPENCV2_XFEATURES2D_HPP=1)
  endif(HAVE_OPENCV2_XFEATURES2D_HPP)

  # OpenCV 5.0 moved AKAZE/BRISK/KAZE/AgastFeatureDetector out of core
  # features2d into cv::xfeatures2d (contrib). AKAZE is a type name, not an
  # addressable symbol, so check_cxx_symbol_exists doesn't apply here - use
  # check_cxx_source_compiles instead.
  include(CheckCXXSourceCompiles)
  set(CMAKE_REQUIRED_INCLUDES_SAVE "${CMAKE_REQUIRED_INCLUDES}")
  set(CMAKE_REQUIRED_INCLUDES "${OPENCV_INCLUDE_DIRS}")
  check_cxx_source_compiles("
    #include <opencv2/xfeatures2d.hpp>
    int main() { cv::Ptr<cv::xfeatures2d::AKAZE> p; return 0; }
  " HAVE_OPENCV_XFEATURES2D_AKAZE)
  set(CMAKE_REQUIRED_INCLUDES "${CMAKE_REQUIRED_INCLUDES_SAVE}")
  if(HAVE_OPENCV_XFEATURES2D_AKAZE)
    add_definitions(-DHAVE_OPENCV_XFEATURES2D_AKAZE=1)
  endif(HAVE_OPENCV_XFEATURES2D_AKAZE)
endif()
if(USE_BARCODE)
  # cv::barcode::BarcodeDetector lives in opencv2/objdetect/barcode.hpp since OpenCV 4.8 (4.5.3-4.7: contrib
  # opencv2/barcode.hpp, which js_barcode_detector.cpp does not use)
  # search OPENCV_INCLUDE_DIRS too: OpenCV 5 installs under include/opencv5
  set(CMAKE_REQUIRED_INCLUDES_SAVE "${CMAKE_REQUIRED_INCLUDES}")
  set(CMAKE_REQUIRED_INCLUDES "${OPENCV_INCLUDE_DIRS}")
  unset(HAVE_OPENCV2_OBJDETECT_BARCODE_HPP CACHE)
  check_include_file_cxx(opencv2/objdetect/barcode.hpp HAVE_OPENCV2_OBJDETECT_BARCODE_HPP)
  set(CMAKE_REQUIRED_INCLUDES "${CMAKE_REQUIRED_INCLUDES_SAVE}")
  if(NOT HAVE_OPENCV2_OBJDETECT_BARCODE_HPP)
    message(FATAL_ERROR
      "USE_BARCODE=ON needs opencv2/objdetect/barcode.hpp (OpenCV >= 4.8), but OpenCV ${OPENCV_VERSION} found at "
      "'${OPENCV_PREFIX}' has none. Point the configure at a newer one with -DOPENCV_PREFIX=<prefix> "
      "(e.g. /opt/opencv-5.1.0-x86_64) or -DOpenCV_DIR=<prefix>/lib/cmake/opencv4, build one with "
      "'./build-opencv.sh host' (installs to /opt/opencv-<ver>-<arch>), or pass -DUSE_BARCODE=OFF.")
  endif()
endif()
if(USE_BARCODE)
  add_definitions(-DUSE_BARCODE=1)
  set(BARCODE_SOURCE js_barcode_detector.cpp)
endif()

check_include_cxx_def(opencv2/photo/segmentation.hpp HAVE_OPENCV2_PHOTO_SEGMENTATION_HPP)
# OpenCV 4 has IntelligentScissorsMB in imgproc
check_include_cxx_def(opencv2/imgproc/segmentation.hpp HAVE_OPENCV2_IMGPROC_SEGMENTATION_HPP)
check_include_cxx_def(opencv2/ximgproc.hpp HAVE_OPENCV2_XIMGPROC_HPP)
check_include_cxx_def(opencv2/alphamat.hpp HAVE_OPENCV2_ALPHAMAT_HPP
                      HAVE_OPENCV2_ALPHAMAT_HPP)
check_include_cxx_def(opencv2/ximgproc/find_ellipses.hpp
                      HAVE_OPENCV2_XIMGPROC_FIND_ELLIPSES_HPP)



#dump(HAVE_OPENCV2_XIMGPROC_HPP HAVE_OPENCV2_XIMGPROC_FIND_ELLIPSES_HPP)

#dump(HAVE_OPENCV2_XIMGPROC_HPP)
if(HAVE_OPENCV2_XIMGPROC_HPP)
  add_definitions(-DHAVE_OPENCV2_XIMGPROC_HPP=1)
  set(OPENCV_XIMGPROC_LIBRARY opencv_ximgproc)
endif(HAVE_OPENCV2_XIMGPROC_HPP)
if(HAVE_OPENCV2_XIMGPROC_FIND_ELLIPSES_HPP)
  add_definitions(-DHAVE_OPENCV2_XIMGPROC_FIND_ELLIPSES_HPP=1)
endif(HAVE_OPENCV2_XIMGPROC_FIND_ELLIPSES_HPP)

include(CheckCXXSymbolExists)
check_cxx_symbol_exists(cv::AffineFeature opencv2/features2d.hpp
                        HAVE_OPENCV_AFFINE_FEATURE)

# aruco/charuco: OpenCV >= 4.8 has them in objdetect (charuco_detector.hpp), older ones in the contrib module
# opencv_aruco (opencv2/aruco.hpp, opencv2/aruco/charuco.hpp); js_aruco.cpp picks whichever exists
check_include_file_cxx(opencv2/objdetect/charuco_detector.hpp HAVE_OPENCV2_CHARUCO_DETECTOR_HPP)
if(HAVE_OPENCV2_CHARUCO_DETECTOR_HPP)
  add_definitions(-DHAVE_OPENCV2_CHARUCO_DETECTOR_HPP=1)
else()
  check_include_file_cxx(opencv2/aruco/charuco.hpp HAVE_OPENCV2_ARUCO_CHARUCO_HPP)
  if(HAVE_OPENCV2_ARUCO_CHARUCO_HPP)
    add_definitions(-DHAVE_OPENCV2_ARUCO_CHARUCO_HPP=1)
    list(APPEND OPENCV_EXTRA_LIBRARIES opencv_aruco)
  endif()
endif()


#dump(HAVE_OPENCV2_FREETYPE_HPP OPENCV_FREETYPE_LIBRARY HAVE_OPENCV2_XFEATURES2D_HPP HAVE_OPENCV_AFFINE_FEATURE)
if(HAVE_OPENCV_AFFINE_FEATURE)
  add_definitions(-DHAVE_OPENCV_AFFINE_FEATURE)
endif(HAVE_OPENCV_AFFINE_FEATURE)

# OpenCV 5.0 moved shape/contour-analysis functions (boundingRect, moments,
# contourArea, approxPolyDP, convexHull, fitEllipse, minAreaRect, Subdiv2D,
# etc.) out of imgproc into a new "geometry" module/header.
check_include_file_cxx(opencv2/geometry.hpp HAVE_OPENCV2_GEOMETRY_HPP)
if(HAVE_OPENCV2_GEOMETRY_HPP)
  add_definitions(-DHAVE_OPENCV2_GEOMETRY_HPP=1)
endif(HAVE_OPENCV2_GEOMETRY_HPP)

# OpenCV 5.0 also moved goodFeaturesToTrack out of imgproc into a new
# "features" module/header (opencv2/features.hpp, new in 5.0).
check_include_file_cxx(opencv2/features.hpp HAVE_OPENCV2_FEATURES_HPP)
if(HAVE_OPENCV2_FEATURES_HPP)
  add_definitions(-DHAVE_OPENCV2_FEATURES_HPP=1)
endif(HAVE_OPENCV2_FEATURES_HPP)

# linearPolar/logPolar were deprecated in 4.x (in favor of warpPolar) and
# fully removed in OpenCV 5.0, with no drop-in replacement declared. Checked
# via decltype so only the declaration is needed, not a full link - some
# local OpenCV 4.x builds pull in libtbb transitively and fail to link a
# throwaway test executable even though the real (shared-library) build
# links fine.
set(CMAKE_REQUIRED_INCLUDES_SAVE "${CMAKE_REQUIRED_INCLUDES}")
set(CMAKE_REQUIRED_INCLUDES "${OPENCV_INCLUDE_DIRS}")
check_cxx_source_compiles("
  #include <opencv2/imgproc.hpp>
  int main() { decltype(&cv::linearPolar) fp = nullptr; return fp == nullptr; }
" HAVE_OPENCV_LINEARPOLAR)
check_cxx_source_compiles("
  #include <opencv2/imgproc.hpp>
  int main() { decltype(&cv::logPolar) fp = nullptr; return fp == nullptr; }
" HAVE_OPENCV_LOGPOLAR)
set(CMAKE_REQUIRED_INCLUDES "${CMAKE_REQUIRED_INCLUDES_SAVE}")
if(HAVE_OPENCV_LINEARPOLAR)
  add_definitions(-DHAVE_OPENCV_LINEARPOLAR=1)
endif(HAVE_OPENCV_LINEARPOLAR)
if(HAVE_OPENCV_LOGPOLAR)
  add_definitions(-DHAVE_OPENCV_LOGPOLAR=1)
endif(HAVE_OPENCV_LOGPOLAR)

# OpenCV 5.0 rewrote the DNN engine: readNetFromCaffe/Darknet/Torch,
# readTorchBlob and shrinkCaffeModel were dropped, Net gained/lost several
# methods, and cv::dnn::DataLayout moved to cv::DataLayout. All landed in the
# same header revision as cv::dnn::ENGINE_AUTO, so one flag gates all of it.
# check_cxx_symbol_exists can't be used here: ENGINE_AUTO is a plain enum
# constant (not addressable), so its "&symbol" probe fails to compile even
# when the symbol exists - use check_cxx_source_compiles instead.
include(CheckCXXSourceCompiles)
set(CMAKE_REQUIRED_INCLUDES_SAVE "${CMAKE_REQUIRED_INCLUDES}")
set(CMAKE_REQUIRED_INCLUDES "${OPENCV_INCLUDE_DIRS}")
check_cxx_source_compiles("
  #include <opencv2/dnn.hpp>
  int main() { int e = cv::dnn::ENGINE_AUTO; return e - e; }
" HAVE_OPENCV_DNN_NEW_ENGINE)
set(CMAKE_REQUIRED_INCLUDES "${CMAKE_REQUIRED_INCLUDES_SAVE}")
if(HAVE_OPENCV_DNN_NEW_ENGINE)
  add_definitions(-DHAVE_OPENCV_DNN_NEW_ENGINE)
endif(HAVE_OPENCV_DNN_NEW_ENGINE)

# The individual cv::dnn::ENGINE_* constants differ between releases: 4.x has
# ENGINE_CLASSIC/ENGINE_NEW/ENGINE_AUTO, 5.0 has ENGINE_AUTO/ENGINE_OPENCV/
# ENGINE_ORT. Probe each one and #define HAVE_OPENCV_DNN_<name>.
foreach(_engine CLASSIC NEW AUTO OPENCV ORT)
  set(CMAKE_REQUIRED_INCLUDES_SAVE "${CMAKE_REQUIRED_INCLUDES}")
  set(CMAKE_REQUIRED_INCLUDES "${OPENCV_INCLUDE_DIRS}")
  check_cxx_source_compiles("
    #include <opencv2/dnn.hpp>
    int main() { int e = cv::dnn::ENGINE_${_engine}; return e - e; }
  " HAVE_OPENCV_DNN_ENGINE_${_engine})
  set(CMAKE_REQUIRED_INCLUDES "${CMAKE_REQUIRED_INCLUDES_SAVE}")
  if(HAVE_OPENCV_DNN_ENGINE_${_engine})
    add_definitions(-DHAVE_OPENCV_DNN_ENGINE_${_engine}=1)
  endif(HAVE_OPENCV_DNN_ENGINE_${_engine})
endforeach(_engine)

# OpenCV 5.0 added cv::dnn::Tokenizer (BPE tokenizer for LLM inference) and
# Net::enable/disable/resetKVCache() for autoregressive attention layers -
# both new in the same header revision as the new DNN engine, but probed
# independently since a given 5.x build's Tokenizer support isn't
# guaranteed to track ENGINE_AUTO exactly. Declaration-only (see
# linearPolar/logPolar above for why).
set(CMAKE_REQUIRED_INCLUDES_SAVE "${CMAKE_REQUIRED_INCLUDES}")
set(CMAKE_REQUIRED_INCLUDES "${OPENCV_INCLUDE_DIRS}")
check_cxx_source_compiles("
  #include <opencv2/dnn.hpp>
  using T = decltype(cv::dnn::Tokenizer::load(std::declval<std::string>()));
  int main() { decltype(&cv::dnn::Net::enableKVCache) fp = nullptr; return fp == nullptr; }
" HAVE_OPENCV_DNN_TOKENIZER)
set(CMAKE_REQUIRED_INCLUDES "${CMAKE_REQUIRED_INCLUDES_SAVE}")
if(HAVE_OPENCV_DNN_TOKENIZER)
  add_definitions(-DHAVE_OPENCV_DNN_TOKENIZER=1)
endif(HAVE_OPENCV_DNN_TOKENIZER)

# OpenCV 5.0 replaced BarcodeDetector's (prototxt_path, model_path) ctor with
# a default ctor and a single-arg (super_resolution_model_path) ctor. Probe
# by resolving overload resolution against the old two-arg ctor via decltype
# (declaration-only - a plain symbol-exists check can't distinguish
# overloads, and actually constructing would require linking opencv_objdetect,
# which some local OpenCV 4.x builds can't do in a standalone test
# executable even though the real shared-library build links fine).
if(USE_BARCODE)
  set(CMAKE_REQUIRED_INCLUDES_SAVE "${CMAKE_REQUIRED_INCLUDES}")
  set(CMAKE_REQUIRED_INCLUDES "${OPENCV_INCLUDE_DIRS}")
  check_cxx_source_compiles("
    #include <opencv2/objdetect/barcode.hpp>
    #include <utility>
    using T = decltype(cv::barcode::BarcodeDetector(std::declval<std::string>(), std::declval<std::string>()));
    int main() { return 0; }
  " HAVE_OPENCV_BARCODE_LEGACY_CTOR)
  set(CMAKE_REQUIRED_INCLUDES "${CMAKE_REQUIRED_INCLUDES_SAVE}")
  if(HAVE_OPENCV_BARCODE_LEGACY_CTOR)
    add_definitions(-DHAVE_OPENCV_BARCODE_LEGACY_CTOR=1)
  endif(HAVE_OPENCV_BARCODE_LEGACY_CTOR)
endif(USE_BARCODE)

# Old deprecated VideoCapture backend constants (VFW/QT/UNICAP/OpenNI-v1/
# Giganetix) and the CAP_PROP_GIGA_FRAME_*_HEIGH typo aliases were dropped in
# OpenCV 5.0. convertFp16() (deprecated in 4.x in favor of Mat::convertTo
# with CV_16F) was fully removed too.
# CAP_VFW is a plain enum constant too - same addressability problem as
# ENGINE_AUTO above, use check_cxx_source_compiles.
set(CMAKE_REQUIRED_INCLUDES_SAVE "${CMAKE_REQUIRED_INCLUDES}")
set(CMAKE_REQUIRED_INCLUDES "${OPENCV_INCLUDE_DIRS}")
check_cxx_source_compiles("
  #include <opencv2/videoio.hpp>
  int main() { int c = cv::CAP_VFW; return c - c; }
" HAVE_OPENCV_CAP_VFW)
set(CMAKE_REQUIRED_INCLUDES "${CMAKE_REQUIRED_INCLUDES_SAVE}")
if(HAVE_OPENCV_CAP_VFW)
  add_definitions(-DHAVE_OPENCV_CAP_VFW=1)
endif(HAVE_OPENCV_CAP_VFW)
# Declaration-only check (see linearPolar/logPolar above for why).
set(CMAKE_REQUIRED_INCLUDES_SAVE "${CMAKE_REQUIRED_INCLUDES}")
set(CMAKE_REQUIRED_INCLUDES "${OPENCV_INCLUDE_DIRS}")
check_cxx_source_compiles("
  #include <opencv2/core.hpp>
  int main() { decltype(&cv::convertFp16) fp = nullptr; return fp == nullptr; }
" HAVE_OPENCV_CONVERT_FP16)
set(CMAKE_REQUIRED_INCLUDES "${CMAKE_REQUIRED_INCLUDES_SAVE}")
if(HAVE_OPENCV_CONVERT_FP16)
  add_definitions(-DHAVE_OPENCV_CONVERT_FP16=1)
endif(HAVE_OPENCV_CONVERT_FP16)

#[[check_include_file_cxx(opencv2/bgsegm.hpp HAVE_OPENCV2_BGSEGM_HPP)
check_library_exists(opencv_bgsegm _ZN2cv6bgsegm30createBackgroundSubtractorLSBPEiiiffffffffii /usr
                     OPENCV_BGSEGM)
if(HAVE_OPENCV2_BGSEGM_HPP AND OPENCV_BGSEGM)
  add_definitions(-DHAVE_OPENCV_BGSEGM)
  set(OPENCV_BGSEGM_LIBRARY opencv_bgsegm)
else(HAVE_OPENCV2_BGSEGM_HPP AND OPENCV_BGSEGM)
  set(OPENCV_BGSEGM_LIBRARY)
endif(HAVE_OPENCV2_BGSEGM_HPP AND OPENCV_BGSEGM)]]
set(OPENCV_BGSEGM_LIBRARY opencv_bgsegm)
if(USE_BARCODE)
  list(APPEND OPENCV_EXTRA_LIBRARIES opencv_objdetect)
endif(USE_BARCODE)
list(APPEND OPENCV_EXTRA_LIBRARIES opencv_xphoto)
if(HAVE_OPENCV2_ALPHAMAT_HPP)
  list(APPEND OPENCV_EXTRA_LIBRARIES opencv_alphamat)
endif(HAVE_OPENCV2_ALPHAMAT_HPP)

check_cxx_standard_flag()

string(REGEX REPLACE " -Wall" "" CMAKE_C_FLAGS "${CMAKE_C_FLAGS}")
string(REGEX REPLACE " -Wall" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")

check_nowarn_flag(-Wno-unused-value)
check_nowarn_flag(-Wno-unused-variable)

if("${CMAKE_CXX_COMPILER_ID}" MATCHES ".*Clang.*")
  check_nowarn_flag(-Wno-deprecated-anon-enum-enum-conversion)
  check_nowarn_flag(-Wno-extern-c-compat)
  check_nowarn_flag(-Wno-implicit-int-float-conversion)
  check_nowarn_flag(-Wno-deprecated-enum-enum-conversion)
endif("${CMAKE_CXX_COMPILER_ID}" MATCHES ".*Clang.*")

#dump(CMAKE_C_FLAGS CMAKE_CXX_FLAGS) dump(CMAKE_CXX_FLAGS_DEBUG)

check_pic_flag(QUICKJS_MODULE_CFLAGS)

#set(DEBUG_OUTPUT TRUE CACHE BOOL "Debug output" FORCE)
#set(DEBUG_MAT FALSE CACHE BOOL "Debug cv::Mat" FORCE)

check_opt_none_flag()

check_debug_gdb_flag()

check_c_compiler_flag("-flto" HAS_F_LTO_FLAG)

if(HAS_F_LTO_FLAG)
  option(ENABLE_LTO "Enable link-time optimization" OFF)
endif(HAS_F_LTO_FLAG)

option(QUICKJS_MODULES "Build .so modules for quickjs" ON)

option(BUILD_SHARED_LIBS "Build shared libraries" ON)

set(USE_LCCV AUTO CACHE STRING
    "Raspberry Pi camera support (LCCV, cv.RaspiCam): ON = required (error if libcamera is missing), AUTO = if libcamera is found, OFF = never")
set_property(CACHE USE_LCCV PROPERTY STRINGS AUTO ON OFF)
set(BUILD_LIBCAMERA OFF CACHE STRING
    "Build libcamera from source (meson, see cmake/BuildLibcamera.cmake): OFF = use an installed one, AUTO = build if none found (or one without Raspberry Pi support on ARM), ON = always build")
set_property(CACHE BUILD_LIBCAMERA PROPERTY STRINGS OFF AUTO ON)

if(ENABLE_LTO)
  set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -flto")
  set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -flto")
endif(ENABLE_LTO)

link_directories(BEFORE ${OPENCV_LIBDIR})

if(USE_LCCV)
  include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/libcamera.cmake)
endif(USE_LCCV)

file(GLOB OPENCV_SOURCES js_*.[ch]pp ${FEATURE2D_SOURCE} include/*.hpp
     src/*.cpp gifenc/gifenc.c algorithms/*.cpp lsd/src/*.cpp
     third_party/Hash-Algorithms/sha1.c third_party/Hash-Algorithms/sha256.c)

list(FILTER OPENCV_SOURCES EXCLUDE REGEX ".*_iterator.cpp")
list(FILTER OPENCV_SOURCES EXCLUDE REGEX ".*js_contour.*")

#dump(OPENCV_SOURCES)

# file(GLOB) returned absolute paths above, so remove by regex (REMOVE_ITEM with
# the bare file name never matched and these were compiled without libcamera).
list(FILTER OPENCV_SOURCES EXCLUDE REGEX ".*/js_(raspi_cam|libcamera_app)\\.cpp$")
if(USE_LCCV)
  list(APPEND OPENCV_SOURCES js_raspi_cam.cpp js_libcamera_app.cpp)
  add_definitions(-DUSE_LCCV=1)
endif(USE_LCCV)

#list(REMOVE_ITEM OPENCV_SOURCES init_module.cpp)
#list(REMOVE_ITEM OPENCV_SOURCES js.hpp js.cpp)

set(CMAKE_CXX11_EXTENSION_COMPILE_OPTION "${CXX_STANDARD_FLAG}" CACHE STRING ""
                                                                      FORCE)

#if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/LCCV")
if(USE_LCCV)
  set(BUILD_SHARED_LIBS OFF)
  set(LCCV_NO_INSTALL TRUE CACHE BOOL "Don't install liblccv")
  # LCCV runs pkg_check_modules(libcamera); a cross toolchain's pkg-config wrapper only sees the sysroot, so a libcamera
  # built outside it needs the plain tool for this one call
  set(_lccv_pkgcfg_old "${PKG_CONFIG_EXECUTABLE}")
  if(LIBCAMERA_PKGCONFIG_DIR)
    find_program(_lccv_plain_pkgconfig NAMES pkg-config pkgconf)
    if(_lccv_plain_pkgconfig)
      set(PKG_CONFIG_EXECUTABLE "${_lccv_plain_pkgconfig}")
    endif(_lccv_plain_pkgconfig)
  endif(LIBCAMERA_PKGCONFIG_DIR)
  add_subdirectory(LCCV)
  set(PKG_CONFIG_EXECUTABLE "${_lccv_pkgcfg_old}")
  include_directories(LCCV/include)
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fPIC -fvisibility=hidden")
  set(LCCV_LIBRARIES "${CMAKE_CURRENT_BINARY_DIR}/LCCV/liblccv.a"
                     ${LIBCAMERA_ALL_LIBRARIES} Threads::Threads)
  set(LCCV_LIBRARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/LCCV"
      CACHE PATH "liblccv library directory")

  link_directories(${LCCV_LIBRARY_DIR})
  list(APPEND opencv_LINK_DIRECTORIES ${LCCV_LIBRARY_DIR})
  # the target, not -llccv: an installed liblccv.so (older, other libcamera/OpenCV) would shadow the in-tree one
  list(APPEND opencv_LIBRARIES liblccv)
endif(USE_LCCV)
#endif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/LCCV")

#add_library(qjs-opencv STATIC ${OPENCV_SOURCES})
#target_compile_definitions(qjs-opencv PRIVATE CONFIG_PREFIX="${CMAKE_INSTALL_PREFIX}")
#target_include_directories(qjs-opencv PUBLIC ${PNG_INCLUDE_DIRS} ${LIBCAMERA_INCLUDE_DIRS})
#if(USE_LCCV)
#  add_dependencies(qjs-opencv liblccv)
#endif(USE_LCCV)
#
#make_module(opencv init_module.cpp)

# make_module() reads <name>_LINK_DIRECTORIES and <name>_LIBRARIES
list(APPEND opencv_LINK_DIRECTORIES ${OPENCV_LIBDIR})
list(APPEND opencv_LIBRARIES
  ${PNG_LINK_LIBRARIES}
  ${OPENCV_XIMGPROC_LIBRARY}
  ${OPENCV_XFEATURES2D_LIBRARY}
  ${OPENCV_FREETYPE_LIBRARY}
  ${OPENCV_BGSEGM_LIBRARY}
  ${OPENCV_EXTRA_LIBRARIES}
  ${OPENCV_LIBRARIES}
  ${OpenCV_LIBS})

if(USE_LCCV)
  list(APPEND opencv_LIBRARIES ${LIBCAMERA_ALL_LIBRARIES})
endif(USE_LCCV)

if(WIN32 OR MINGW)
  set(QUICKJS_LIBRARY_DIR "${QUICKJS_PREFIX}/bin")
  set(QUICKJS_MODULE_DEPENDENCIES quickjs)
endif(WIN32 OR MINGW)

set(QUICKJS_MODULE_CFLAGS "-fvisibility=hidden")

make_module(opencv ${OPENCV_SOURCES})

# what make_module() does not know about: where OpenCV lives and the install prefix
set(OPENCV_TARGETS)

foreach(T qjs-opencv qjs-opencv-static)
  if(TARGET ${T})
    list(APPEND OPENCV_TARGETS ${T})
    target_compile_definitions(${T} PRIVATE CONFIG_PREFIX="${CMAKE_INSTALL_PREFIX}")
    target_include_directories(${T} PUBLIC ${OpenCV_INCLUDE_DIRS})
  endif(TARGET ${T})
endforeach()

if(TARGET qjs-opencv)
  # not only the module dir, which make_module() sets: OpenCV and libcamera live elsewhere
  set_target_properties(qjs-opencv PROPERTIES INSTALL_RPATH "${CMAKE_INSTALL_RPATH}")
endif(TARGET qjs-opencv)

# Force-included into every TU so that a cv::Exception escaping any binding
# becomes a catchable JS exception instead of unwinding through QuickJS's C
# frames into std::terminate(). It shadows the JS_CFUNC_*/JS_CGETSET_*/JS_CTOR_*
# macros, so it has to be seen before any function table - hence -include rather
# than a #include in each file. See include/js_exception_guard.hpp.
foreach(T ${OPENCV_TARGETS})
  target_compile_options(
    ${T} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-include${CMAKE_CURRENT_SOURCE_DIR}/include/js_exception_guard.hpp>")

  if(USE_LCCV)
    add_dependencies(${T} liblccv)
  endif(USE_LCCV)
endforeach()

if(OPENCV_FREETYPE_LIBRARY)
  message(STATUS "OpenCV freetype: ${OPENCV_FREETYPE_LIBRARY}")
endif(OPENCV_FREETYPE_LIBRARY)

# command-line tools, installed without the .js suffix (shebang: qjsm)
install(PROGRAMS tools/opencv-imgproc.js DESTINATION bin RENAME opencv-imgproc)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/flower-detect.js)
  install(PROGRAMS tools/flower-detect.js DESTINATION bin RENAME flower-detect)
endif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tools/flower-detect.js)

# exif-find: picture search by capture month and GPS position (exiv2, threads)
option(USE_EXIV2 "Build tools/exif-find when exiv2 is found" ON)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND AND USE_EXIV2)
  pkg_check_modules(EXIV2 QUIET IMPORTED_TARGET exiv2)
endif(PkgConfig_FOUND AND USE_EXIV2)

if(EXIV2_FOUND)
  find_package(Threads REQUIRED)
  add_executable(exif-find tools/exif-find.cpp)
  target_compile_features(exif-find PRIVATE cxx_std_17)
  target_link_libraries(exif-find PRIVATE PkgConfig::EXIV2 Threads::Threads)
  install(TARGETS exif-find RUNTIME DESTINATION bin)
else(EXIV2_FOUND)
  message(STATUS "exiv2 not found, tools/exif-find is not built")
endif(EXIV2_FOUND)

# tests/unittests/*.js (tinytest-based) run under qjsm against the
# freshly built opencv.so - QUICKJS_MODULE_PATH points at this build
# directory (where make_module() puts it) rather than any
# previously installed copy. tinytest.js itself isn't a test file.
enable_testing()

if(QJSM)
  file(GLOB QJS_UNITTEST_FILES "${CMAKE_CURRENT_SOURCE_DIR}/tests/unittests/test_*.js")
  foreach(QJS_UNITTEST_FILE ${QJS_UNITTEST_FILES})
    get_filename_component(QJS_UNITTEST_NAME "${QJS_UNITTEST_FILE}" NAME_WE)
    add_test(NAME "${QJS_UNITTEST_NAME}" COMMAND "${QJSM}" "${QJS_UNITTEST_FILE}")
    set_tests_properties(
      "${QJS_UNITTEST_NAME}" PROPERTIES ENVIRONMENT
      "QUICKJS_MODULE_PATH=${CMAKE_CURRENT_BINARY_DIR}")
  endforeach()
else(QJSM)
  message(WARNING "qjsm not found - tests/unittests/*.js will not be registered with ctest/make test")
endif(QJSM)
