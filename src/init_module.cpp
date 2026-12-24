#include <quickjs.h>
#include "util.hpp"
#include <stddef.h>

extern "C" int js_clahe_init(JSContext*, JSModuleDef*);
extern "C" int js_cv_init(JSContext*, JSModuleDef*);
extern "C" int js_draw_init(JSContext*, JSModuleDef*);
extern "C" int js_line_init(JSContext*, JSModuleDef*);
extern "C" int js_mat_init(JSContext*, JSModuleDef*);
extern "C" int js_affine3_init(JSContext*, JSModuleDef*);
extern "C" int js_point_init(JSContext*, JSModuleDef*);
extern "C" int js_rect_init(JSContext*, JSModuleDef*);
extern "C" int js_rotated_rect_init(JSContext*, JSModuleDef*);
extern "C" int js_size_init(JSContext*, JSModuleDef*);
extern "C" int js_subdiv2d_init(JSContext*, JSModuleDef*);
extern "C" int js_umat_init(JSContext*, JSModuleDef*);
extern "C" int js_utility_init(JSContext*, JSModuleDef*);
extern "C" int js_video_capture_init(JSContext*, JSModuleDef*);
extern "C" int js_line_segment_detector_init(JSContext*, JSModuleDef*);
extern "C" int js_fast_line_detector_init(JSContext*, JSModuleDef*);
extern "C" int js_highgui_init(JSContext*, JSModuleDef*);
extern "C" int js_imgproc_init(JSContext*, JSModuleDef*);
extern "C" int js_video_writer_init(JSContext*, JSModuleDef*);
extern "C" int js_keypoint_init(JSContext*, JSModuleDef*);
extern "C" int js_dmatch_init(JSContext*, JSModuleDef*);
extern "C" int js_feature2d_init(JSContext*, JSModuleDef*);
extern "C" int js_libcamera_app_init(JSContext*, JSModuleDef*);
extern "C" int js_raspi_cam_init(JSContext*, JSModuleDef*);
extern "C" int js_bg_subtractor_init(JSContext*, JSModuleDef*);
extern "C" int js_white_balancer_init(JSContext*, JSModuleDef*);
extern "C" int js_barcode_detector_init(JSContext*, JSModuleDef*);
extern "C" int js_calib3d_init(JSContext*, JSModuleDef*);
#if __has_include(<opencv2/dnn_superres.hpp>)
extern "C" int js_dnn_superres_init(JSContext*, JSModuleDef*);
#endif
extern "C" int js_qrcode_detector_init(JSContext*, JSModuleDef*);
#if __has_include(<opencv2/stitching.hpp>)
extern "C" int js_stitcher_init(JSContext*, JSModuleDef*);
#endif
extern "C" int js_kalman_filter_init(JSContext*, JSModuleDef*);
extern "C" int js_photo_init(JSContext*, JSModuleDef*);
extern "C" int js_algorithms_init(JSContext*, JSModuleDef*);
extern "C" int js_ximgproc_init(JSContext*, JSModuleDef*);
extern "C" int js_filestorage_init(JSContext*, JSModuleDef*);
extern "C" int js_filenode_init(JSContext*, JSModuleDef*);
extern "C" int js_fisheye_init(JSContext*, JSModuleDef*);
extern "C" int js_matx_init(JSContext*, JSModuleDef*);
extern "C" int js_vector_init(JSContext*, JSModuleDef*);
extern "C" int js_aruco_init(JSContext*, JSModuleDef*);
extern "C" int js_dnn_init(JSContext*, JSModuleDef*);
extern "C" int js_opengl_init(JSContext*, JSModuleDef*);
extern "C" int js_commandlineparser_init(JSContext*, JSModuleDef*);
extern "C" int js_range_init(JSContext*, JSModuleDef*);
extern "C" int js_psimpl_init(JSContext*, JSModuleDef*);
extern "C" int js_xphoto_init(JSContext*, JSModuleDef*);
extern "C" int js_alphamat_init(JSContext*, JSModuleDef*);
#if defined(HAVE_OPENCV2_PHOTO_SEGMENTATION_HPP) || defined(HAVE_OPENCV2_IMGPROC_SEGMENTATION_HPP)
extern "C" int js_intelligent_scissors_init(JSContext*, JSModuleDef*);
#endif

extern "C" void js_clahe_export(JSContext*, JSModuleDef*);
extern "C" void js_cv_export(JSContext*, JSModuleDef*);
extern "C" void js_draw_export(JSContext*, JSModuleDef*);
extern "C" void js_line_export(JSContext*, JSModuleDef*);
extern "C" void js_mat_export(JSContext*, JSModuleDef*);
extern "C" void js_affine3_export(JSContext*, JSModuleDef*);
extern "C" void js_point_export(JSContext*, JSModuleDef*);
extern "C" void js_rect_export(JSContext*, JSModuleDef*);
extern "C" void js_rotated_rect_export(JSContext*, JSModuleDef*);
extern "C" void js_size_export(JSContext*, JSModuleDef*);
extern "C" void js_subdiv2d_export(JSContext*, JSModuleDef*);
extern "C" void js_umat_export(JSContext*, JSModuleDef*);
extern "C" void js_utility_export(JSContext*, JSModuleDef*);
extern "C" void js_video_capture_export(JSContext*, JSModuleDef*);
extern "C" void js_line_segment_detector_export(JSContext*, JSModuleDef*);
extern "C" void js_fast_line_detector_export(JSContext*, JSModuleDef*);
extern "C" void js_highgui_export(JSContext*, JSModuleDef*);
extern "C" void js_imgproc_export(JSContext*, JSModuleDef*);
extern "C" void js_video_writer_export(JSContext*, JSModuleDef*);
extern "C" void js_keypoint_export(JSContext*, JSModuleDef*);
extern "C" void js_dmatch_export(JSContext*, JSModuleDef*);
extern "C" void js_feature2d_export(JSContext*, JSModuleDef*);
extern "C" void js_libcamera_app_export(JSContext*, JSModuleDef*);
extern "C" void js_raspi_cam_export(JSContext*, JSModuleDef*);
extern "C" void js_bg_subtractor_export(JSContext*, JSModuleDef*);
extern "C" void js_white_balancer_export(JSContext*, JSModuleDef*);
extern "C" void js_barcode_detector_export(JSContext*, JSModuleDef*);
extern "C" void js_calib3d_export(JSContext*, JSModuleDef*);
#if __has_include(<opencv2/dnn_superres.hpp>)
extern "C" void js_dnn_superres_export(JSContext*, JSModuleDef*);
#endif
extern "C" void js_qrcode_detector_export(JSContext*, JSModuleDef*);
#if __has_include(<opencv2/stitching.hpp>)
extern "C" void js_stitcher_export(JSContext*, JSModuleDef*);
#endif
extern "C" void js_kalman_filter_export(JSContext*, JSModuleDef*);
extern "C" void js_photo_export(JSContext*, JSModuleDef*);
extern "C" void js_algorithms_export(JSContext*, JSModuleDef*);
extern "C" void js_ximgproc_export(JSContext*, JSModuleDef*);
extern "C" void js_filestorage_export(JSContext*, JSModuleDef*);
extern "C" void js_filenode_export(JSContext*, JSModuleDef*);
extern "C" void js_fisheye_export(JSContext*, JSModuleDef*);
extern "C" void js_matx_export(JSContext*, JSModuleDef*);
extern "C" void js_vector_export(JSContext*, JSModuleDef*);
extern "C" void js_aruco_export(JSContext*, JSModuleDef*);
extern "C" void js_dnn_export(JSContext*, JSModuleDef*);
extern "C" void js_opengl_export(JSContext*, JSModuleDef*);
extern "C" void js_commandlineparser_export(JSContext*, JSModuleDef*);
extern "C" void js_range_export(JSContext*, JSModuleDef*);
extern "C" void js_psimpl_export(JSContext*, JSModuleDef*);
extern "C" void js_xphoto_export(JSContext*, JSModuleDef*);
extern "C" void js_alphamat_export(JSContext*, JSModuleDef*);
#if defined(HAVE_OPENCV2_PHOTO_SEGMENTATION_HPP) || defined(HAVE_OPENCV2_IMGPROC_SEGMENTATION_HPP)
extern "C" void js_intelligent_scissors_export(JSContext*, JSModuleDef*);
#endif

int
js_opencv_init(JSContext* ctx, JSModuleDef* m) {
  js_cv_init(ctx, m);
  js_highgui_init(ctx, m);
  js_imgproc_init(ctx, m);
  js_clahe_init(ctx, m);
  js_draw_init(ctx, m);
  js_line_init(ctx, m);
  js_mat_init(ctx, m);
  js_affine3_init(ctx, m);
  js_point_init(ctx, m);
  js_rect_init(ctx, m);
  js_rotated_rect_init(ctx, m);
  js_size_init(ctx, m);
  js_subdiv2d_init(ctx, m);
  js_umat_init(ctx, m);
  js_utility_init(ctx, m);
  js_video_capture_init(ctx, m);
  js_video_writer_init(ctx, m);
  js_line_segment_detector_init(ctx, m);
  js_fast_line_detector_init(ctx, m);
  js_keypoint_init(ctx, m);
  js_dmatch_init(ctx, m);
#ifdef USE_FEATURE2D
  js_feature2d_init(ctx, m);
#endif
#ifdef USE_LCCV
  js_libcamera_app_init(ctx, m);
#endif
#ifdef USE_LCCV
  js_raspi_cam_init(ctx, m);
#endif
  js_bg_subtractor_init(ctx, m);
  js_white_balancer_init(ctx, m);
#ifdef USE_BARCODE
  js_barcode_detector_init(ctx, m);
#endif
  js_calib3d_init(ctx, m);
#if __has_include(<opencv2/dnn_superres.hpp>)
  js_dnn_superres_init(ctx, m);
#endif
  js_qrcode_detector_init(ctx, m);
#if __has_include(<opencv2/stitching.hpp>)
  js_stitcher_init(ctx, m);
#endif
  js_kalman_filter_init(ctx, m);
  js_photo_init(ctx, m);
  js_algorithms_init(ctx, m);
#ifdef HAVE_OPENCV2_XIMGPROC_HPP
  js_ximgproc_init(ctx, m);
#endif
  js_filestorage_init(ctx, m);
  js_filenode_init(ctx, m);
  js_fisheye_init(ctx, m);
  // js_matx_init(ctx, m);
  js_vector_init(ctx, m);
  js_aruco_init(ctx, m);
  js_dnn_init(ctx, m);
  js_opengl_init(ctx, m);
  js_commandlineparser_init(ctx, m);
  js_range_init(ctx, m);
  js_psimpl_init(ctx, m);
  js_xphoto_init(ctx, m);
#ifdef HAVE_OPENCV2_ALPHAMAT_HPP
  js_alphamat_init(ctx, m);
#endif
#if defined(HAVE_OPENCV2_PHOTO_SEGMENTATION_HPP) || defined(HAVE_OPENCV2_IMGPROC_SEGMENTATION_HPP)
  js_intelligent_scissors_init(ctx, m);
#endif

  return 0;
}

#if defined(JS_SHARED_LIBRARY) && defined(JS_OPENCV_MODULE)
#define JS_INIT_MODULE js_init_module
#else
#define JS_INIT_MODULE js_init_module_opencv
#endif

extern "C" VISIBLE JSModuleDef*
JS_INIT_MODULE(JSContext* ctx, const char* module_name) {
  JSModuleDef* m;

  if(!(m = JS_NewCModule(ctx, module_name, &js_opencv_init)))
    return NULL;

  js_cv_export(ctx, m);
  js_highgui_export(ctx, m);
  js_imgproc_export(ctx, m);
  js_clahe_export(ctx, m);
  js_draw_export(ctx, m);
  js_line_export(ctx, m);
  js_mat_export(ctx, m);
  js_affine3_export(ctx, m);
  js_point_export(ctx, m);
  js_rect_export(ctx, m);
  js_rotated_rect_export(ctx, m);
  js_size_export(ctx, m);
  js_subdiv2d_export(ctx, m);
  js_umat_export(ctx, m);
  js_utility_export(ctx, m);
  js_video_capture_export(ctx, m);
  js_video_writer_export(ctx, m);
  js_line_segment_detector_export(ctx, m);
  js_fast_line_detector_export(ctx, m);
  js_keypoint_export(ctx, m);
  js_dmatch_export(ctx, m);
#ifdef USE_FEATURE2D
  js_feature2d_export(ctx, m);
#endif
#ifdef USE_LCCV
  js_libcamera_app_export(ctx, m);
#endif
#ifdef USE_LCCV
  js_raspi_cam_export(ctx, m);
#endif
  js_bg_subtractor_export(ctx, m);
  js_white_balancer_export(ctx, m);
#ifdef USE_BARCODE
  js_barcode_detector_export(ctx, m);
#endif
  js_calib3d_export(ctx, m);
#if __has_include(<opencv2/dnn_superres.hpp>)
  js_dnn_superres_export(ctx, m);
#endif
  js_qrcode_detector_export(ctx, m);
#if __has_include(<opencv2/stitching.hpp>)
  js_stitcher_export(ctx, m);
#endif
  js_kalman_filter_export(ctx, m);
  js_photo_export(ctx, m);
  js_algorithms_export(ctx, m);
#ifdef HAVE_OPENCV2_XIMGPROC_HPP
  js_ximgproc_export(ctx, m);
#endif
  js_filestorage_export(ctx, m);
  js_filenode_export(ctx, m);
  js_fisheye_export(ctx, m);
  // js_matx_export(ctx, m);
  js_vector_export(ctx, m);
  js_aruco_export(ctx, m);
  js_dnn_export(ctx, m);
  js_opengl_export(ctx, m);
  js_commandlineparser_export(ctx, m);
  js_range_export(ctx, m);
  js_psimpl_export(ctx, m);
  js_xphoto_export(ctx, m);
#ifdef HAVE_OPENCV2_ALPHAMAT_HPP
  js_alphamat_export(ctx, m);
#endif
#if defined(HAVE_OPENCV2_PHOTO_SEGMENTATION_HPP) || defined(HAVE_OPENCV2_IMGPROC_SEGMENTATION_HPP)
  js_intelligent_scissors_export(ctx, m);
#endif

  return m;
}
