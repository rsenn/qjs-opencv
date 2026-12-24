#include "include/js_matvec.hpp"
#include "cutils.h"
#include "js_cv.hpp"
#include "js_mat.hpp"
#include "js_object.hpp"
#include "js_point.hpp"
#include "js_rect.hpp"
#include "js_rotated_rect.hpp"
#include "js_size.hpp"
#include "js_umat.hpp"
#include "js_vector.hpp"
#include "include/geometry.hpp"
#include "include/jsbindings.hpp"
#include "include/js_array.hpp"
#include "include/js_typed_array.hpp"
#include "include/js_inputoutputarray.hpp"
#include <opencv2/video/tracking.hpp>
#include <quickjs.h>
#include "include/util.hpp"
#include <cassert>
#include <stddef.h>
#include <array>
#include <cstdint>
#include <iostream>
#include <map>
#include <memory>
#include <opencv2/imgproc.hpp>
#ifdef HAVE_OPENCV2_GEOMETRY_HPP
#include <opencv2/geometry.hpp>
#endif
#ifdef HAVE_OPENCV2_FEATURES_HPP
#include <opencv2/features.hpp>
#endif

#include <string>
#include <vector>
#include "lsd_opencv.hpp"

enum {
  HIER_NEXT = 0,
  HIER_PREV,
  HIER_CHILD,
  HIER_PARENT,
};

typedef cv::Ptr<cv::GeneralizedHough> JSGeneralizedHoughData;

extern "C" {
thread_local JSValue generalized_hough_proto = JS_UNDEFINED, generalized_hough_class = JS_UNDEFINED, generalized_hough_params_proto = JS_UNDEFINED;
thread_local JSClassID js_generalized_hough_class_id = 0;
}

JSGeneralizedHoughData*
js_generalized_hough_data(JSValueConst val) {
  return static_cast<JSGeneralizedHoughData*>(JS_GetOpaque(val, js_generalized_hough_class_id));
}

JSGeneralizedHoughData*
js_generalized_hough_data2(JSContext* ctx, JSValueConst val) {
  return static_cast<JSGeneralizedHoughData*>(JS_GetOpaque2(ctx, val, js_generalized_hough_class_id));
}

static JSValue
js_generalized_hough_constructor(JSContext* ctx, JSValueConst new_target, int argc, JSValueConst argv[]) {
  JSGeneralizedHoughData* gh;
  JSValue obj = JS_UNDEFINED, proto;

  if(!(gh = js_allocate<JSGeneralizedHoughData>(ctx)))
    return JS_EXCEPTION;

  new(gh) JSGeneralizedHoughData();

  /* using new_target to get the prototype is necessary when the class is extended. */
  proto = JS_GetPropertyStr(ctx, new_target, "prototype");
  if(JS_IsException(proto))
    goto fail;

  obj = JS_NewObjectProtoClass(ctx, proto, js_generalized_hough_class_id);
  JS_FreeValue(ctx, proto);

  if(JS_IsException(obj))
    goto fail;

  JS_SetOpaque(obj, gh);

  return obj;

fail:
  js_deallocate(ctx, gh);
  JS_FreeValue(ctx, obj);
  return JS_EXCEPTION;
}

static JSValue
js_generalized_hough_new(JSContext* ctx, const JSGeneralizedHoughData& arg) {
  JSGeneralizedHoughData* ptr;

  if(!(ptr = js_allocate<JSGeneralizedHoughData>(ctx)))
    return JS_EXCEPTION;

  new(ptr) JSGeneralizedHoughData(arg);

  JSValue obj = JS_NewObjectProtoClass(ctx, generalized_hough_proto, js_generalized_hough_class_id);

  JS_SetOpaque(obj, ptr);

  return obj;
}

void
js_generalized_hough_finalizer(JSRuntime* rt, JSValue val) {
  JSGeneralizedHoughData* gh;

  if((gh = js_generalized_hough_data(val))) {
    gh->~JSGeneralizedHoughData();

    js_deallocate(rt, gh);
  }
}

enum {
  GENERALIZED_HOUGH_DETECT = 0,
  GENERALIZED_HOUGH_GET_CANNY_HIGH_THRES,
  GENERALIZED_HOUGH_GET_CANNY_LOW_THRES,
  GENERALIZED_HOUGH_GET_DP,
  GENERALIZED_HOUGH_GET_MAX_BUFFER_SIZE,
  GENERALIZED_HOUGH_GET_MIN_DIST,
  GENERALIZED_HOUGH_GET_LEVELS,
  GENERALIZED_HOUGH_GET_VOTES_THRESHOLD,
  GENERALIZED_HOUGH_SET_CANNY_HIGH_THRES,
  GENERALIZED_HOUGH_SET_CANNY_LOW_THRES,
  GENERALIZED_HOUGH_SET_DP,
  GENERALIZED_HOUGH_SET_MAX_BUFFER_SIZE,
  GENERALIZED_HOUGH_SET_MIN_DIST,
  GENERALIZED_HOUGH_SET_TEMPLATE,
  GENERALIZED_HOUGH_SET_LEVELS,
  GENERALIZED_HOUGH_SET_VOTES_THRESHOLD,
};

static JSValue
js_generalized_hough_method(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSGeneralizedHoughData* gh;
  JSValue ret = JS_UNDEFINED;

  if(!(gh = js_generalized_hough_data2(ctx, this_val)))
    return JS_EXCEPTION;

  try {
    switch(magic) {
      case GENERALIZED_HOUGH_DETECT: {
        if(argc >= 4) {
          JSInputArray edges = js_cv_inputarray(ctx, argv[0]);
          JSInputArray dx = js_cv_inputarray(ctx, argv[1]), dy = js_cv_inputarray(ctx, argv[2]);
          JSOutputArray positions = js_cv_outputarray(ctx, argv[3]), votes = cv::noArray();

          if(argc > 4)
            votes = js_cv_outputarray(ctx, argv[4]);

          gh->get()->detect(edges, dx, dy, positions, votes);
        } else {
          JSInputArray image = js_cv_inputarray(ctx, argv[0]);
          JSOutputArray positions = js_cv_outputarray(ctx, argv[1]), votes = cv::noArray();

          if(argc > 2)
            votes = js_cv_outputarray(ctx, argv[2]);

          gh->get()->detect(image, positions, votes);
        }

        break;
      }

      case GENERALIZED_HOUGH_GET_CANNY_HIGH_THRES: {
        ret = JS_NewInt32(ctx, gh->get()->getCannyHighThresh());
        break;
      }

      case GENERALIZED_HOUGH_GET_CANNY_LOW_THRES: {
        ret = JS_NewInt32(ctx, gh->get()->getCannyLowThresh());
        break;
      }

      case GENERALIZED_HOUGH_GET_DP: {
        ret = JS_NewFloat64(ctx, gh->get()->getDp());
        break;
      }

      case GENERALIZED_HOUGH_GET_MAX_BUFFER_SIZE: {
        ret = JS_NewInt32(ctx, gh->get()->getMaxBufferSize());
        break;
      }

      case GENERALIZED_HOUGH_GET_MIN_DIST: {
        ret = JS_NewInt32(ctx, gh->get()->getMinDist());
        break;
      }

      case GENERALIZED_HOUGH_GET_LEVELS: {
        auto* ptr = gh->get();

        cv::GeneralizedHoughBallard* ballard;
        cv::GeneralizedHoughGuil* guil;

        if((ballard = dynamic_cast<cv::GeneralizedHoughBallard*>(ptr))) {
          ret = js_value_from(ctx, ballard->getLevels());
        } else if((guil = dynamic_cast<cv::GeneralizedHoughGuil*>(ptr))) {
          ret = js_value_from(ctx, guil->getLevels());
        } else {
          ret = JS_ThrowInternalError(ctx, "GeneralizedHough is none of Ballard/Guil");
        }

        break;
      }

      case GENERALIZED_HOUGH_GET_VOTES_THRESHOLD: {
        auto* ptr = gh->get();

        cv::GeneralizedHoughBallard* ballard;

        if((ballard = dynamic_cast<cv::GeneralizedHoughBallard*>(ptr))) {
          ret = js_value_from(ctx, ballard->getVotesThreshold());
        } else {
          ret = JS_ThrowInternalError(ctx, "GeneralizedHough is not GeneralizedHoughBallard");
        }

        break;
      }

      case GENERALIZED_HOUGH_SET_CANNY_HIGH_THRES: {
        gh->get()->setCannyHighThresh(js_value_to<int32_t>(ctx, argv[0]));
        break;
      }

      case GENERALIZED_HOUGH_SET_CANNY_LOW_THRES: {
        gh->get()->setCannyLowThresh(js_value_to<int32_t>(ctx, argv[0]));
        break;
      }

      case GENERALIZED_HOUGH_SET_DP: {
        gh->get()->setDp(js_value_to<double>(ctx, argv[0]));
        break;
      }

      case GENERALIZED_HOUGH_SET_MAX_BUFFER_SIZE: {
        gh->get()->setMaxBufferSize(js_value_to<int32_t>(ctx, argv[0]));
        break;
      }

      case GENERALIZED_HOUGH_SET_MIN_DIST: {
        gh->get()->setMinDist(js_value_to<int32_t>(ctx, argv[0]));
        break;
      }

      case GENERALIZED_HOUGH_SET_TEMPLATE: {
        if(argc >= 3) {
          JSInputArray edges = js_cv_inputarray(ctx, argv[0]), dx = js_cv_inputarray(ctx, argv[1]), dy = js_cv_inputarray(ctx, argv[2]);
          JSPointData<int> templCenter{-1, -1};

          if(argc > 3)
            js_value_to(ctx, argv[3], templCenter);

          gh->get()->setTemplate(edges, dx, dy, templCenter);
        } else {
          JSInputArray templ = js_cv_inputarray(ctx, argv[0]);
          JSPointData<int> templCenter{-1, -1};

          if(argc > 1)
            js_value_to(ctx, argv[1], templCenter);

          gh->get()->setTemplate(templ, templCenter);
        }
        break;
      }

      case GENERALIZED_HOUGH_SET_LEVELS: {
        auto* ptr = gh->get();

        cv::GeneralizedHoughBallard* ballard;
        cv::GeneralizedHoughGuil* guil;

        if((ballard = dynamic_cast<cv::GeneralizedHoughBallard*>(ptr))) {
          ballard->setLevels(js_value_to<int32_t>(ctx, argv[0]));
        } else if((guil = dynamic_cast<cv::GeneralizedHoughGuil*>(ptr))) {
          guil->setLevels(js_value_to<int32_t>(ctx, argv[0]));
        } else {
          ret = JS_ThrowInternalError(ctx, "GeneralizedHough is none of Ballard/Guil");
        }

        break;
      }

      case GENERALIZED_HOUGH_SET_VOTES_THRESHOLD: {
        auto* ptr = gh->get();

        cv::GeneralizedHoughBallard* ballard;

        if((ballard = dynamic_cast<cv::GeneralizedHoughBallard*>(ptr))) {
          ballard->setVotesThreshold(js_value_to<int32_t>(ctx, argv[0]));
        } else {
          ret = JS_ThrowInternalError(ctx, "GeneralizedHough is not GeneralizedHoughBallard");
        }

        break;
      }
    }
  } catch(const cv::Exception& e) { ret = js_cv_throw(ctx, e); }

  return ret;
}

JSClassDef js_generalized_hough_class = {
    .class_name = "GeneralizedHough",
    .finalizer = js_generalized_hough_finalizer,
};

const JSCFunctionListEntry js_generalized_hough_proto_funcs[] = {
    JS_CFUNC_MAGIC_DEF("detect", 2, js_generalized_hough_method, GENERALIZED_HOUGH_DETECT),
    JS_CFUNC_MAGIC_DEF("getCannyHighThresh", 0, js_generalized_hough_method, GENERALIZED_HOUGH_GET_CANNY_HIGH_THRES),
    JS_CFUNC_MAGIC_DEF("getCannyLowThresh", 0, js_generalized_hough_method, GENERALIZED_HOUGH_GET_CANNY_LOW_THRES),
    JS_CFUNC_MAGIC_DEF("getDp", 0, js_generalized_hough_method, GENERALIZED_HOUGH_GET_DP),
    JS_CFUNC_MAGIC_DEF("getMaxBufferSize", 0, js_generalized_hough_method, GENERALIZED_HOUGH_GET_MAX_BUFFER_SIZE),
    JS_CFUNC_MAGIC_DEF("getMinDist", 0, js_generalized_hough_method, GENERALIZED_HOUGH_GET_MIN_DIST),
    JS_CFUNC_MAGIC_DEF("getLevels", 0, js_generalized_hough_method, GENERALIZED_HOUGH_GET_LEVELS),
    JS_CFUNC_MAGIC_DEF("getVotesThreshold", 0, js_generalized_hough_method, GENERALIZED_HOUGH_GET_VOTES_THRESHOLD),
    JS_CFUNC_MAGIC_DEF("setCannyHighThresh", 1, js_generalized_hough_method, GENERALIZED_HOUGH_SET_CANNY_HIGH_THRES),
    JS_CFUNC_MAGIC_DEF("setCannyLowThresh", 1, js_generalized_hough_method, GENERALIZED_HOUGH_SET_CANNY_LOW_THRES),
    JS_CFUNC_MAGIC_DEF("setDp", 1, js_generalized_hough_method, GENERALIZED_HOUGH_SET_DP),
    JS_CFUNC_MAGIC_DEF("setMaxBufferSize", 1, js_generalized_hough_method, GENERALIZED_HOUGH_SET_MAX_BUFFER_SIZE),
    JS_CFUNC_MAGIC_DEF("setMinDist", 1, js_generalized_hough_method, GENERALIZED_HOUGH_SET_MIN_DIST),
    JS_CFUNC_MAGIC_DEF("setTemplate", 1, js_generalized_hough_method, GENERALIZED_HOUGH_SET_TEMPLATE),
    JS_CFUNC_MAGIC_DEF("setLevels", 1, js_generalized_hough_method, GENERALIZED_HOUGH_SET_LEVELS),
    JS_CFUNC_MAGIC_DEF("setVotesThreshold", 1, js_generalized_hough_method, GENERALIZED_HOUGH_SET_VOTES_THRESHOLD),
    JS_DELETE_DEF,
    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "GeneralizedHough", JS_PROP_CONFIGURABLE),
};

const JSCFunctionListEntry js_generalized_hough_static_funcs[] = {};

static JSValue
js_cv_blur(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  cv::Mat* image;
  JSSizeData<int> size;
  JSPointData<int> anchor = {-1, -1};
  double sigmaX, sigmaY = 0;
  JSInputOutputArray input, output;
  int32_t borderType = cv::BORDER_DEFAULT;
  JSValue ret;

  if(js_is_noarray((input = js_cv_inputoutputarray(ctx, argv[0]))))
    return JS_ThrowInternalError(ctx, "argument 1 not an array!");

  if(js_is_noarray((output = js_cv_inputoutputarray(ctx, argv[1]))))
    return JS_ThrowInternalError(ctx, "argument 2 not an array!");

  if(argc < 3)
    return JS_EXCEPTION;

  size = js_size_get(ctx, argv[2]);

  if(argc > 3)
    js_point_read(ctx, argv[3], &anchor);

  cv::blur(input, output, size, anchor);

  return JS_UNDEFINED;
}

static JSValue
js_cv_bounding_rect(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSRectData<double> rect;
  JSImageArgument input(ctx, argv[0]);

  rect = cv::boundingRect(input);
  return js_rect_wrap(ctx, rect);
}

static JSValue
js_cv_gaussian_blur(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSSizeData<double> size;
  double sigmaX, sigmaY = 0;
  int32_t borderType = cv::BORDER_DEFAULT;
  JSImageArgument input(ctx, argv[0]);
  JSImageArgument output(ctx, argv[1]);

  if(js_is_noarray(input) || js_is_noarray(output))
    return JS_ThrowInternalError(ctx, "argument 1 or argument 2 not an array!");

  size = js_size_get(ctx, argv[2]);

  JS_ToFloat64(ctx, &sigmaX, argv[3]);
  if(argc > 4)
    JS_ToFloat64(ctx, &sigmaY, argv[4]);
  if(argc > 5)
    JS_ToInt32(ctx, &borderType, argv[5]);

  // std::cerr << "cv::GaussianBlur size=" << size << " sigmaX=" << sigmaX << " sigmaY=" <<
  // sigmaY
  // << " borderType=" << borderType << std::endl;
  cv::GaussianBlur(input, output, size, sigmaX, sigmaY, borderType);

  return JS_UNDEFINED;
}

static JSValue
js_cv_corner_harris(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  cv::Mat* image;
  double k;
  int32_t blockSize, ksize, borderType = cv::BORDER_DEFAULT;
  JSImageArgument input(ctx, argv[0]);
  JSImageArgument output(ctx, argv[1]);

  if(js_is_noarray(input) || js_is_noarray(output))
    return JS_ThrowInternalError(ctx, "argument 1 or argument 2 not an array!");

  JS_ToInt32(ctx, &blockSize, argv[2]);
  JS_ToInt32(ctx, &ksize, argv[3]);

  JS_ToFloat64(ctx, &k, argv[4]);

  if(argc > 5)
    JS_ToInt32(ctx, &borderType, argv[5]);

  cv::cornerHarris(input, output, blockSize, ksize, k, borderType);

  return JS_UNDEFINED;
}

#if CV_VERSION_MAJOR > 4 || CV_VERSION_MINOR >= 11
#define HAVE_APPROX_POLY_N

/* approxPolyN(curve, approxCurve, nsides, epsilonPercentage?, ensureConvex?):
   curve and approxCurve are Mats (CV_32SC2 or CV_32FC2) */
static JSValue
js_cv_approx_poly_n(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  int32_t nsides = 0;
  double epsilon_percentage = -1;

  if(argc < 3)
    return JS_ThrowTypeError(ctx, "approxPolyN(curve, approxCurve, nsides, epsilonPercentage, ensureConvex)");

  JSInputArray curve = js_cv_inputarray(ctx, argv[0]);
  JSOutputArray approx = js_cv_outputarray(ctx, argv[1]);

  JS_ToInt32(ctx, &nsides, argv[2]);

  if(argc > 3)
    JS_ToFloat64(ctx, &epsilon_percentage, argv[3]);

  const bool ensure_convex = argc > 4 ? JS_ToBool(ctx, argv[4]) : true;

  try {
    cv::approxPolyN(curve, approx, nsides, epsilon_percentage, ensure_convex);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}
#endif

static JSValue
js_cv_hough_lines(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSValueConst array;
  double rho, theta;
  int32_t threshold;
  double srn = 0, stn = 0, min_theta = 0, max_theta = CV_PI;
  std::vector<cv::Vec2f> lines;
  size_t i;
  double angle = 0, scale = 1;
  cv::Mat m;

  JSValue ret;
  if(argc < 5)
    return JS_EXCEPTION;

  JSImageArgument image(ctx, argv[0]);

  /* lines: a Mat as in opencv.js (Nx1 CV_32FC2), or a plain array of [rho, theta] */
  cv::Mat* lines_mat = js_mat_data_nothrow(argv[1]);

  if(js_is_noarray(image) || (!lines_mat && !js_is_array(ctx, argv[1])))
    return JS_ThrowTypeError(ctx, "HoughLines(image, lines, ...): lines must be a Mat or an array");

  array = argv[1];
  JS_ToFloat64(ctx, &rho, argv[2]);
  JS_ToFloat64(ctx, &theta, argv[3]);
  JS_ToInt32(ctx, &threshold, argv[4]);

  if(argc > 5)
    JS_ToFloat64(ctx, &srn, argv[5]);

  if(argc > 6)
    JS_ToFloat64(ctx, &stn, argv[6]);

  if(argc > 7)
    JS_ToFloat64(ctx, &min_theta, argv[7]);

  if(argc > 8)
    JS_ToFloat64(ctx, &max_theta, argv[8]);

  try {
    if(lines_mat) {
      cv::HoughLines(image, *lines_mat, rho, theta, threshold, srn, stn, min_theta, max_theta);
      return JS_UNDEFINED;
    }

    cv::HoughLines(image, lines, rho, theta, threshold, srn, stn, min_theta, max_theta);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  i = 0;

  for(const cv::Vec2f& line : lines) {
    JSValue v = JS_NewArray(ctx);

    JS_SetPropertyUint32(ctx, v, 0, JS_NewFloat64(ctx, line[0]));
    JS_SetPropertyUint32(ctx, v, 1, JS_NewFloat64(ctx, line[1]));

    JS_SetPropertyUint32(ctx, argv[1], i++, v);
  }

  return JS_UNDEFINED;
}

static JSValue
js_cv_hough_lines_p(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSValueConst array;
  double rho, theta;
  int32_t threshold;
  double minLineLength = 0, maxLineGap = 0;

  std::vector<cv::Vec4i> lines;
  size_t i;

  double angle = 0, scale = 1;
  cv::Mat m;

  JSValue ret;
  if(argc < 5)
    return JS_EXCEPTION;

  JSImageArgument src(ctx, argv[0]);
  JSImageArgument dst(ctx, argv[1]);

  if(js_is_noarray(src) || js_is_noarray(dst))
    return JS_ThrowInternalError(ctx, "src or dst not an array!");

  array = argv[1];
  JS_ToFloat64(ctx, &rho, argv[2]);
  JS_ToFloat64(ctx, &theta, argv[3]);
  JS_ToInt32(ctx, &threshold, argv[4]);

  if(argc > 5)
    JS_ToFloat64(ctx, &minLineLength, argv[5]);
  if(argc > 6)
    JS_ToFloat64(ctx, &maxLineGap, argv[6]);

  cv::HoughLinesP(src, lines, rho, theta, threshold, minLineLength, maxLineGap);

  cv::Mat(lines).copyTo(dst);

  /* i = 0;
    js_array_truncate(ctx, array, 0);

    for(const auto& line : lines) {
      JSValue v = js_line_new(ctx, line[0], line[1], line[2], line[3]);

      JS_SetPropertyUint32(ctx, array, i++, v);
    }*/

  return JS_UNDEFINED;
}

static JSValue
js_cv_hough_circles(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSValueConst array;
  int32_t method, minRadius = 0, maxRadius = 0;
  double dp, minDist, param1 = 100, param2 = 100;
  size_t i;
  JSValue ret;

  if(argc < 5)
    return JS_EXCEPTION;

  JSImageArgument image(ctx, argv[0]);
  JSOutputArrayOf<cv::Vec3f> circles(ctx, argv[1]);

  /*  if(js_is_noarray(image) || !js_is_array(ctx, argv[1]))
      return JS_ThrowInternalError(ctx, "argument 1 or argument 2 not an array!");*/

  array = argv[1];
  JS_ToInt32(ctx, &method, argv[2]);
  JS_ToFloat64(ctx, &dp, argv[3]);
  JS_ToFloat64(ctx, &minDist, argv[4]);

  if(argc > 5)
    JS_ToFloat64(ctx, &param1, argv[5]);
  if(argc > 6)
    JS_ToFloat64(ctx, &param2, argv[6]);
  if(argc > 7)
    JS_ToInt32(ctx, &minRadius, argv[7]);
  if(argc > 8)
    JS_ToInt32(ctx, &maxRadius, argv[8]);

  cv::HoughCircles(image, circles, method, dp, minDist, param1, param2, minRadius, maxRadius);

  /* i = 0;
   js_array_truncate(ctx, array, 0);

   for(auto& circle : circles) {

     JSValue v = js_array_from(ctx, begin(circle), end(circle));

     JS_SetPropertyUint32(ctx, array, i++, v);
   }*/

  return JS_UNDEFINED;
}

static JSValue
js_cv_canny(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  double threshold1, threshold2;
  int32_t apertureSize = 3;
  bool L2gradient = false;

  JSImageArgument image(ctx, argv[0]);
  JSImageArgument edges(ctx, argv[1]);

  if(js_is_noarray(image) || js_is_noarray(edges))
    return JS_ThrowInternalError(ctx, "argument 1 or argument 2 not an array!");

  JS_ToFloat64(ctx, &threshold1, argv[2]);
  JS_ToFloat64(ctx, &threshold2, argv[3]);

  if(argc > 4)
    JS_ToInt32(ctx, &apertureSize, argv[4]);

  if(argc > 5)
    L2gradient = JS_ToBool(ctx, argv[5]);

  // std::cerr << "cv::Canny threshold1=" << threshold1 << " threshold2=" << threshold2 << "
  // apertureSize=" << apertureSize << " L2gradient=" << L2gradient << std::endl;

  cv::Canny(image, edges, threshold1, threshold2, apertureSize, L2gradient);

  return JS_UNDEFINED;
}

static JSValue
js_cv_good_features_to_track(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  cv::Mat *image, *corners, *mask = nullptr;
  int32_t maxCorners, blockSize = 3, gradientSize;
  double qualityLevel, minDistance, k = 0.04;
  bool useHarrisDetector = false;
  int argind;

  image = js_mat_data2(ctx, argv[0]);
  corners = js_mat_data2(ctx, argv[1]);

  if(image == nullptr || corners == nullptr || image->empty())
    return JS_ThrowInternalError(ctx, "argument 1 or argument 2 not an array!");

  JS_ToInt32(ctx, &maxCorners, argv[2]);
  JS_ToFloat64(ctx, &qualityLevel, argv[3]);
  JS_ToFloat64(ctx, &minDistance, argv[4]);

  if(argc > 5)
    mask = js_mat_data2(ctx, argv[5]);

  if(argc > 6)
    JS_ToInt32(ctx, &blockSize, argv[6]);

  argind = 7;

  if(argc > argind) {
    if(JS_IsNumber(argv[argind])) {
      JS_ToInt32(ctx, &gradientSize, argv[argind]);
      argind++;
    }
  }
  if(argc > argind) {
    useHarrisDetector = JS_ToBool(ctx, argv[argind]);
    argind++;
  }
  if(argc > argind)
    JS_ToFloat64(ctx, &k, argv[argind]);

  if(argind == 9)
    cv::goodFeaturesToTrack(
        *image, *corners, maxCorners, qualityLevel, minDistance, mask ? *mask : cv::noArray(), blockSize, gradientSize, useHarrisDetector, k);
  else
    cv::goodFeaturesToTrack(*image, *corners, maxCorners, qualityLevel, minDistance, mask ? *mask : cv::noArray(), blockSize, useHarrisDetector, k);

  return JS_UNDEFINED;
}

enum {
  CONVERT_COLOR,
  CONVERT_COLOR_TWOPLANE,
  CONVERT_DEMOSAICING,
};

static JSValue
js_cv_cvt_color(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  int32_t code = -1, dstCn = 0;

  JSImageArgument src(ctx, argv[0]);
  JSImageArgument dst(ctx, argv[1]);

  if(js_is_noarray(src) || js_is_noarray(dst))
    return JS_ThrowInternalError(ctx, "src or dst not an array!");

  try {
    switch(magic) {
      case CONVERT_COLOR: {

        JS_ToInt32(ctx, &code, argv[2]);

        if(argc > 3)
          JS_ToInt32(ctx, &dstCn, argv[3]);

        cv::cvtColor(src, dst, code, dstCn);

        break;
      }

      case CONVERT_COLOR_TWOPLANE: {
        JSInputOutputArray dst2 = js_cv_inputoutputarray(ctx, argv[2]);

        JS_ToInt32(ctx, &code, argv[3]);

        cv::cvtColorTwoPlane(src, dst, dst2, code);
        break;
      }

      case CONVERT_DEMOSAICING: {
        JS_ToInt32(ctx, &code, argv[2]);

        if(argc > 3)
          JS_ToInt32(ctx, &dstCn, argv[3]);

        cv::demosaicing(src, dst, code, dstCn);
        break;
      }
    }
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  /*after = cv::getTickCount();
  double t = static_cast<double>(after - before) / cv::getTickFrequency();
  std::cerr << "cv::cvtColor duration = " << t << "s" << std::endl;*/

  return JS_UNDEFINED;
}

static JSValue
js_cv_equalize_hist(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSImageArgument src(ctx, argv[0]);
  JSImageArgument dst(ctx, argv[1]);

  if(js_is_noarray(src) || js_is_noarray(dst))
    return JS_ThrowInternalError(ctx, "src or dst not an array!");

  cv::equalizeHist(src, dst);
  return JS_UNDEFINED;
}

static JSValue
js_cv_threshold(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  double thresh, maxval;
  int32_t type;

  JSImageArgument src(ctx, argv[0]);
  JSImageArgument dst(ctx, argv[1]);

  if(js_is_noarray(src) || js_is_noarray(dst))
    return JS_ThrowInternalError(ctx, "src or dst not an array!");

  JS_ToFloat64(ctx, &thresh, argv[2]);
  JS_ToFloat64(ctx, &maxval, argv[3]);
  JS_ToInt32(ctx, &type, argv[4]);

  cv::threshold(src, dst, thresh, maxval, type);
  return JS_UNDEFINED;
}

static JSValue
js_cv_bilateral_filter(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  double sigmaColor, sigmaSpace;
  int32_t d, borderType = cv::BORDER_DEFAULT;
  JSImageArgument src(ctx, argv[0]);
  JSImageArgument dst(ctx, argv[1]);

  if(js_is_noarray(src) || js_is_noarray(dst))
    return JS_ThrowInternalError(ctx, "src or dst not an array!");

  JS_ToInt32(ctx, &d, argv[2]);

  JS_ToFloat64(ctx, &sigmaColor, argv[3]);
  JS_ToFloat64(ctx, &sigmaSpace, argv[4]);

  if(argc > 5)
    JS_ToInt32(ctx, &borderType, argv[5]);

  cv::bilateralFilter(src, dst, d, sigmaColor, sigmaSpace, borderType);
  return JS_UNDEFINED;
}

// cv.matchTemplate(image, templ, result, method[, mask]) - opencv.js's real
// call shape (js_template_matching_matchTemplate.html always passes mask,
// as an empty Mat when unused; cv::matchTemplate treats an empty _mask as
// "no mask" internally, same as every other optional _InputArray in
// OpenCV, so no special-casing is needed here).
static JSValue
js_cv_match_template(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  if(argc < 4)
    return JS_ThrowTypeError(ctx, "matchTemplate expects (image, templ, result, method[, mask])");

  JSInputArray image = js_cv_inputarray(ctx, argv[0]);
  JSInputArray templ = js_cv_inputarray(ctx, argv[1]);
  JSOutputArray result = js_cv_outputarray(ctx, argv[2]);
  int32_t method = 0;
  JS_ToInt32(ctx, &method, argv[3]);
  JSInputArray mask = argc > 4 ? js_cv_inputarray(ctx, argv[4]) : JSInputArray(cv::noArray());

  cv::matchTemplate(image, templ, result, method, mask);

  return JS_UNDEFINED;
}

static JSValue
js_cv_calc_hist(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  std::vector<cv::Mat> images;
  std::vector<int> channels, histSize;
  std::vector<std::vector<float>> ranges;
  cv::Mat *mask, *hist;
  int32_t dims;
  bool uniform = true, accumulate = false;

  if(js_array_to(ctx, argv[0], images) == -1)
    return JS_EXCEPTION;

  if(js_array_to(ctx, argv[1], channels) == -1)
    return JS_EXCEPTION;

  mask = js_mat_data2(ctx, argv[2]);
  hist = js_mat_data2(ctx, argv[3]);

  if(mask == nullptr || hist == nullptr || argc < 7)
    return JS_ThrowTypeError(ctx, "calcHist expects (images, channels, mask, hist, dims, histSize, ranges[, uniform[, accumulate]])");

  JS_ToInt32(ctx, &dims, argv[4]);

  if(js_array_to(ctx, argv[5], histSize) == -1)
    return JS_EXCEPTION;

  if(js_array_to(ctx, argv[6], ranges) == -1)
    return JS_EXCEPTION;

  if(argc > 7)
    uniform = JS_ToBool(ctx, argv[7]);

  if(argc > 8)
    accumulate = JS_ToBool(ctx, argv[8]);

  std::vector<const float*> rangePtr(ranges.size());

  for(size_t i = 0; i < ranges.size(); i++) {
    if(ranges[i].size() < 2)
      ranges[i].resize(2);

    rangePtr[i] = ranges[i].data();
  }

  cv::calcHist(
      const_cast<const cv::Mat*>(images.data()), images.size(), channels.data(), *mask, *hist, dims, histSize.data(), rangePtr.data(), uniform, accumulate);

  return JS_UNDEFINED;
}

// cv.calcBackProject(images, channels, hist, backProject, ranges[, scale])
// - opencv.js's real call shape (js_histogram_backprojection_calcBackProject
// .html/js_meanshift.html/js_camshift.html all use it as the second step
// right after calcHist). See BUGS: opencvjs-calcbackproject-missing.
static JSValue
js_cv_calc_back_project(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  std::vector<cv::Mat> images;
  std::vector<int> channels;
  std::vector<std::vector<float>> ranges;
  cv::Mat* hist;
  cv::Mat* backProject;
  double scale = 1;

  if(argc < 5)
    return JS_ThrowTypeError(ctx, "calcBackProject expects (images, channels, hist, backProject, ranges[, scale])");

  if(js_array_to(ctx, argv[0], images) == -1)
    return JS_EXCEPTION;

  if(js_array_to(ctx, argv[1], channels) == -1)
    return JS_EXCEPTION;

  hist = js_mat_data2(ctx, argv[2]);
  backProject = js_mat_data2(ctx, argv[3]);

  if(hist == nullptr || backProject == nullptr)
    return JS_ThrowTypeError(ctx, "calcBackProject expects (images, channels, hist, backProject, ranges[, scale])");

  if(js_array_to(ctx, argv[4], ranges) == -1)
    return JS_EXCEPTION;

  if(argc > 5)
    JS_ToFloat64(ctx, &scale, argv[5]);

  std::vector<const float*> rangePtr(ranges.size());

  for(size_t i = 0; i < ranges.size(); i++) {
    if(ranges[i].size() < 2)
      ranges[i].resize(2);

    rangePtr[i] = ranges[i].data();
  }

  try {
    cv::calcBackProject(
        const_cast<const cv::Mat*>(images.data()), images.size(), channels.data(), *hist, *backProject, rangePtr.data(), scale);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

static JSValue
js_cv_morphology(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSPointData<double> anchor = cv::Point(-1, -1);
  int32_t iterations = 1, borderType = cv::BORDER_CONSTANT;
  cv::Scalar borderValue = cv::morphologyDefaultBorderValue();
  JSImageArgument src(ctx, argv[0]);
  JSImageArgument dst(ctx, argv[1]);
  JSImageArgument kernel(ctx, argv[2]);

  if(js_is_noarray(src) || js_is_noarray(dst) || js_is_noarray(kernel) || argc < 3)
    return JS_ThrowInternalError(ctx, "src or dst or kernel not an array!");

  if(argc > 3)
    if(!js_point_read(ctx, argv[3], &anchor))
      return JS_EXCEPTION;

  if(argc > 4)
    JS_ToInt32(ctx, &iterations, argv[4]);

  if(argc > 5)
    JS_ToInt32(ctx, &borderType, argv[5]);

  if(argc > 6) {
    std::vector<double> value;
    if(!js_is_array(ctx, argv[6]))
      return JS_EXCEPTION;

    js_array_to(ctx, argv[6], value);
    borderValue = cv::Scalar(value[0], value[1], value[2], value[3]);
  }

  try {
    switch(magic) {
      case 0: cv::dilate(src, dst, kernel, anchor, iterations, borderType, borderValue); break;
      case 1: cv::erode(src, dst, kernel, anchor, iterations, borderType, borderValue); break;
    }
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

static JSValue
js_cv_morphology_ex(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSPointData<double> anchor = cv::Point(-1, -1);

  int32_t op, iterations = 1, borderType = cv::BORDER_CONSTANT;
  cv::Scalar borderValue = cv::morphologyDefaultBorderValue();

  JSImageArgument src(ctx, argv[0]);
  JSImageArgument dst(ctx, argv[1]);

  JS_ToInt32(ctx, &op, argv[2]);
  JSImageArgument kernel(ctx, argv[3]);

  if(js_is_noarray(src) || js_is_noarray(dst) || js_is_noarray(kernel) || argc < 3)
    return JS_ThrowInternalError(ctx, "src or dst or kernel not an array!");

  if(argc > 4)
    if(!js_point_read(ctx, argv[4], &anchor))
      return JS_EXCEPTION;

  if(argc > 5)
    JS_ToInt32(ctx, &iterations, argv[5]);

  if(argc > 6)
    JS_ToInt32(ctx, &borderType, argv[6]);

  if(argc > 7) {
    std::vector<double> value;
    if(!js_is_array(ctx, argv[7]))
      return JS_EXCEPTION;

    js_array_to(ctx, argv[7], value);
    borderValue = cv::Scalar(value[0], value[1], value[2], value[3]);
  }

  cv::morphologyEx(src, dst, op, kernel, anchor, iterations, borderType, borderValue);
  return JS_UNDEFINED;
}

static JSValue
js_cv_median_blur(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  int32_t ksize;
  JSImageArgument src(ctx, argv[0]);
  JSImageArgument dst(ctx, argv[1]);

  if(js_is_noarray(src) || js_is_noarray(dst))
    return JS_ThrowInternalError(ctx, "src or dst not an array!");

  JS_ToInt32(ctx, &ksize, argv[2]);

  assert(ksize >= 1);
  assert(ksize % 2 == 1);

  cv::medianBlur(src, dst, ksize);
  return JS_UNDEFINED;
}

static JSValue
js_cv_lsd(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  std::vector<cv::Vec4i> lines;
  std::vector<double> width, prec, nfa;
  JSInputArray src = js_cv_inputarray(ctx, argv[0]);

  if(src.empty())
    return JS_ThrowInternalError(ctx, "argument 1 must be Mat or UMat");

  // lines = js_cv_inputoutputarray(ctx, argv[1]);

  cv::Ptr<cv::LSD> ls = cv::createLSDPtr(::LSD_REFINE_ADV);

  ls->detect(src, lines, width, prec, nfa);

  if(!js_is_array(ctx, argv[1]))
    return JS_ThrowTypeError(ctx, "argument 2 must be line array");

  js_array_copy(ctx, argv[1], reinterpret_cast<JSLineData<int>*>(lines.data()), reinterpret_cast<JSLineData<int>*>(lines.data() + lines.size()));

  if(argc > 2) {
    if(!js_is_array(ctx, argv[2]))
      return JS_ThrowTypeError(ctx, "argument 3 must be array");
    js_array_copy(ctx, argv[2], width);

    if(argc > 3) {
      if(!js_is_array(ctx, argv[3]))
        return JS_ThrowTypeError(ctx, "argument 4 must be array");
      js_array_copy(ctx, argv[3], prec);

      if(argc > 4) {
        if(!js_is_array(ctx, argv[4]))
          return JS_ThrowTypeError(ctx, "argument 5 must be array");
        js_array_copy(ctx, argv[4], nfa);
      }
    }
  }

  return JS_UNDEFINED;
}

// Frees a std::vector<cv::Vec4i> heap-allocated (via js_mallocz) to back a
// zero-copy ArrayBuffer -- same placement-new/free_func pattern as
// js_mat_free_func, just with a real destructor call since (unlike cv::Mat)
// the vector's cleanup isn't equivalent to a no-op release().
static void
js_vec4i_free_func(JSRuntime* rt, void* opaque, void* ptr) {
  auto* vec = static_cast<std::vector<cv::Vec4i>*>(opaque);
  vec->~vector();
  js_free_rt(rt, vec);
}

static JSValue
js_cv_find_contours(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSInputArray input = js_cv_inputarray(ctx, argv[0]);
  int32_t mode = cv::RETR_TREE;
  int32_t approx = cv::CHAIN_APPROX_SIMPLE;
  cv::Point offset(0, 0);

  /* hierarchy: a Mat as in opencv.js, or a plain JS array that gets one
   * [next, previous, firstChild, parent] array per contour */
  const bool hier_array = JS_IsArray(ctx, argv[2]);
  cv::Mat hier_mat;
  JSOutputArray hier = hier_array ? JSOutputArray(hier_mat) : js_cv_outputarray(ctx, argv[2]);

  /* contours: a MatVector / PointVectorVector as in opencv.js, or a plain JS
   * array that gets one CV_32SC2 Mat per contour */
  const bool contours_array = JS_IsArray(ctx, argv[1]);
  auto* matvector = contours_array ? nullptr : JSVector<cv::Mat>::fromJS(argv[1]);
  auto* pointvectorvector = contours_array || matvector ? nullptr : JSVector<std::vector<cv::Point>>::fromJS(argv[1]);

  if(!contours_array && !matvector && !pointvectorvector)
    return JS_ThrowTypeError(ctx, "findContours() argument 2 must be an array, a MatVector or a PointVectorVector");

  if(argc > 3)
    JS_ToInt32(ctx, &mode, argv[3]);
  if(argc > 4)
    JS_ToInt32(ctx, &approx, argv[4]);

  if(contours_array) {
    JSMatVec list(ctx, argv[1], true);

    cv::findContours(input, list.vec, hier, mode, approx, offset);
  } else if(matvector)
    cv::findContours(input, *JSVector<cv::Mat>::fromJS(ctx, argv[1]), hier, mode, approx, offset);
  else
    cv::findContours(input, *JSVector<std::vector<cv::Point>>::fromJS(ctx, argv[1]), hier, mode, approx, offset);

  if(hier_array) {
    const cv::Vec4i* rows = hier_mat.empty() ? nullptr : hier_mat.ptr<cv::Vec4i>();
    const size_t n = hier_mat.total();

    JS_SetPropertyStr(ctx, argv[2], "length", JS_NewInt32(ctx, 0));

    for(size_t i = 0; i < n; i++) {
      JSValue row = JS_NewArray(ctx);

      for(uint32_t k = 0; k < 4; k++)
        JS_SetPropertyUint32(ctx, row, k, JS_NewInt32(ctx, rows[i][k]));

      JS_SetPropertyUint32(ctx, argv[2], i, row);
    }
  }

  return JS_UNDEFINED;
}

/**
 * @brief Get argv[i] as a JSInputOutputArray suitable for contour/shape
 * functions that reject CV_64F point data (arcLength, pointPolygonTest,
 * isContourConvex, ... all assert depth == CV_32S || depth == CV_32F).
 *
 * A cv.Contour's own storage is double-precision, so its InputArray comes
 * back as CV_64F; convert it to CV_32F on demand, backed by `scratch` so the
 * result stays valid for the rest of the caller's function body. Any other
 * source (Mat CV_32SC2, PointVector, ...) already satisfies the depth
 * requirement and is returned unconverted.
 */
static JSInputOutputArray
js_shape_inputoutputarray(JSContext* ctx, JSValueConst value, cv::Mat& scratch) {
  JSInputOutputArray arr = js_cv_inputoutputarray(ctx, value);

  if(!js_is_noarray(arr) && arr.depth() == CV_64F) {
    arr.getMat().convertTo(scratch, CV_32F);
    arr = scratch;
  }

  return arr;
}

static JSValue
js_cv_point_polygon_test(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  cv::Mat converted;
  JSInputOutputArray contour = js_shape_inputoutputarray(ctx, argv[0], converted);
  JSPointData<float> point;
  bool measureDist = false;

  if(js_is_noarray(contour))
    return JS_EXCEPTION;

  point = js_point_get(ctx, argv[1]);
  if(argc > 2)
    measureDist = JS_ToBool(ctx, argv[2]);

  try {
    return JS_NewFloat64(ctx, cv::pointPolygonTest(contour, point, measureDist));
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }
}

enum {
  MOTION_ACCUMULATE = 0,
  MOTION_ACCUMULATE_PRODUCT,
  MOTION_ACCUMULATE_SQUARE,
  MOTION_ACCUMULATE_WEIGHTED,
  MOTION_CREATE_HANNING_WINDOW,
  MOTION_DIV_SPECTRUMS,
  MOTION_PHASE_CORRELATE,
};

static JSValue
js_imgproc_motion(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSInputOutputArray src;
  JSValue ret = JS_UNDEFINED;

  src = argc >= 1 ? js_cv_inputoutputarray(ctx, argv[0]) : cv::noArray();

  try {
    switch(magic) {
      case MOTION_ACCUMULATE: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        JSInputArray mask = cv::noArray();
        if(argc > 2)
          mask = js_cv_inputarray(ctx, argv[2]);
        cv::accumulate(src, dst, mask);
        break;
      }

      case MOTION_ACCUMULATE_PRODUCT: {
        JSInputArray src2 = js_cv_inputarray(ctx, argv[1]);
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[2]);
        JSInputArray mask = cv::noArray();
        if(argc > 3)
          mask = js_cv_inputarray(ctx, argv[3]);
        cv::accumulateProduct(src, src2, dst, mask);
        break;
      }

      case MOTION_ACCUMULATE_SQUARE: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        JSInputArray mask = cv::noArray();
        if(argc > 2)
          mask = js_cv_inputarray(ctx, argv[2]);
        cv::accumulateSquare(src, dst, mask);
        break;
      }

      case MOTION_ACCUMULATE_WEIGHTED: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        double alpha;
        JSInputArray mask = cv::noArray();
        JS_ToFloat64(ctx, &alpha, argv[2]);
        if(argc > 3)
          mask = js_cv_inputarray(ctx, argv[3]);
        cv::accumulateWeighted(src, dst, alpha, mask);
        break;
      }

      case MOTION_CREATE_HANNING_WINDOW: {
        JSSizeData<int> winSize;
        int32_t type;
        js_size_read(ctx, argv[1], &winSize);
        JS_ToInt32(ctx, &type, argv[2]);
        cv::createHanningWindow(src, winSize, type);
        break;
      }

      case MOTION_DIV_SPECTRUMS: {
        JSInputOutputArray b = js_cv_inputoutputarray(ctx, argv[1]);
        JSInputOutputArray c = js_cv_inputoutputarray(ctx, argv[2]);
        int32_t flags;
        BOOL conjB = FALSE;
        JS_ToInt32(ctx, &flags, argv[3]);

        if(argc > 4)
          conjB = JS_ToBool(ctx, argv[4]);

        cv::divSpectrums(src, b, c, flags, conjB);
        break;
      }

      case MOTION_PHASE_CORRELATE: {
        JSInputArray src2 = js_cv_inputarray(ctx, argv[1]), window = cv::noArray();
        double response = 0;
        JSPointData<double> result;
        if(argc > 2)
          window = js_cv_inputarray(ctx, argv[2]);

        result = cv::phaseCorrelate(src, src2, window, &response);
        ret = js_point_new(ctx, result);
        break;
      }
    }
  } catch(const cv::Exception& e) { ret = js_cv_throw(ctx, e); }

  return ret;
}

enum {
  MISC_ADAPTIVE_THRESHOLD = 0,
  MISC_BLEND_LINEAR,
  MISC_DISTANCE_TRANSFORM,
  MISC_FLOOD_FILL,
  MISC_GRAB_CUT,
  MISC_INTEGRAL,
  MISC_WATERSHED,
  MISC_APPLY_COLORMAP,
  MISC_MOMENTS,
};

static JSValue
js_imgproc_misc(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSInputOutputArray src;
  JSValue ret = JS_UNDEFINED;

  src = argc >= 1 ? js_cv_inputoutputarray(ctx, argv[0]) : cv::noArray();

  try {
    switch(magic) {
      case MISC_ADAPTIVE_THRESHOLD: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        double maxValue, C;
        int32_t adaptiveMethod, thresholdType, blockSize;
        JS_ToFloat64(ctx, &maxValue, argv[2]);
        JS_ToInt32(ctx, &adaptiveMethod, argv[3]);
        JS_ToInt32(ctx, &thresholdType, argv[4]);
        JS_ToInt32(ctx, &blockSize, argv[5]);
        JS_ToFloat64(ctx, &C, argv[6]);

        cv::adaptiveThreshold(src, dst, maxValue, adaptiveMethod, thresholdType, blockSize, C);
        break;
      }

      case MISC_BLEND_LINEAR: {
        JSInputArray src2 = js_cv_inputarray(ctx, argv[1]);
        JSInputArray weights1 = js_cv_inputarray(ctx, argv[2]);
        JSInputArray weights2 = js_cv_inputarray(ctx, argv[3]);
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[4]);
        cv::blendLinear(src, src2, weights1, weights2, dst);

        break;
      }

      case MISC_DISTANCE_TRANSFORM: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        JSInputOutputArray labels = js_cv_inputoutputarray(ctx, argv[2]);
        int32_t distanceType, maskSize, labelType = cv::DIST_LABEL_CCOMP;
        JS_ToInt32(ctx, &distanceType, argv[3]);
        JS_ToInt32(ctx, &maskSize, argv[4]);
        if(argc > 5)
          JS_ToInt32(ctx, &labelType, argv[5]);
        // XXX: overload
        cv::distanceTransform(src, dst, labels, distanceType, maskSize, labelType);
        break;
      }

      case MISC_FLOOD_FILL: {
        JSPointData<int> seedPoint;
        JSColorData<double> newVal;
        JSRectData<int> rect, *rectPtr = 0;
        cv::Scalar loDiff = cv::Scalar(), upDiff = cv::Scalar();
        int32_t flags = 4;

        js_point_read(ctx, argv[1], &seedPoint);
        js_color_read(ctx, argv[2], &newVal);
        if(js_rect_read(ctx, argv[3], &rect)) {
          rectPtr = &rect;
        }
        js_array_to(ctx, argv[4], loDiff);
        js_array_to(ctx, argv[5], upDiff);

        if(argc > 6)
          JS_ToInt32(ctx, &flags, argv[6]);
        // XXX: overload
        ret = JS_NewInt32(ctx, cv::floodFill(src, seedPoint, cv::Scalar(newVal), rectPtr, loDiff, upDiff, flags));

        /* opencv.js mutates the passed-in `rect` object in place with the
         * flood-filled bounding box - match that instead of leaving argv[3]
         * unchanged. See BUGS: floodfill-rect-output-not-written-back. */
        if(rectPtr)
          js_rect_write(ctx, argv[3], JSRectData<double>(rectPtr->x, rectPtr->y, rectPtr->width, rectPtr->height));
        break;
      }

      case MISC_GRAB_CUT: {
        JSInputOutputArray mask = js_cv_inputoutputarray(ctx, argv[1]);
        JSRectData<int> rect;
        JSInputOutputArray bgdModel, fgdModel;
        int32_t iterCount, mode = cv::GC_EVAL;
        js_rect_read(ctx, argv[2], &rect);
        bgdModel = js_cv_inputoutputarray(ctx, argv[3]);
        fgdModel = js_cv_inputoutputarray(ctx, argv[4]);
        JS_ToInt32(ctx, &iterCount, argv[5]);
        if(argc > 6)
          JS_ToInt32(ctx, &mode, argv[6]);
        cv::grabCut(src, mask, rect, bgdModel, fgdModel, iterCount, mode);
        break;
      }

      case MISC_INTEGRAL: {
        JSInputOutputArray sum = js_cv_inputoutputarray(ctx, argv[1]);
        int32_t sdepth = -1;
        if(argc > 2)
          JS_ToInt32(ctx, &sdepth, argv[2]);
        // XXX: overload
        cv::integral(src, sum, sdepth);
        break;
      }

      case MISC_WATERSHED: {
        JSInputOutputArray markers = js_cv_inputoutputarray(ctx, argv[1]);
        cv::watershed(src, markers);
        break;
      }

      case MISC_APPLY_COLORMAP: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);

        if(JS_IsNumber(argv[2])) {
          int32_t colormap;
          JS_ToInt32(ctx, &colormap, argv[2]);
          cv::applyColorMap(src, dst, colormap);
        } else {
          JSInputArray colormap = js_cv_inputarray(ctx, argv[2]);
          cv::applyColorMap(src, dst, colormap);
        }
        break;
      }

      case MISC_MOMENTS: {
        BOOL binaryImage = false;
        cv::Moments moments;
        std::map<std::string, double> moments_map;

        if(argc >= 2)
          binaryImage = JS_ToBool(ctx, argv[1]);

        /* Real cv::moments()/opencv.js decide points-vs-raster from the
         * actual InputArray content (checkVector(2), see
         * modules/geometry/src/moments.cpp), not from `binaryImage` - that
         * flag only controls how a raster image is thresholded. Gating on
         * `!binaryImage` here meant a genuine raster Mat passed with
         * binaryImage=false (valid opencv.js usage, for intensity-weighted
         * image moments) got silently parsed as an empty polygon instead,
         * producing all-zero moments with no error. Only take the
         * plain-JS-array-of-points path when argv[0] actually is a plain
         * JS array (which the generic `src` InputArray resolver above
         * can't parse as Nx2 points); anything else (Mat, TypedArray, ...)
         * goes straight through cv::moments(src, binaryImage) so OpenCV's
         * own auto-detection decides. See BUGS:
         * moments-binaryimage-controls-input-interpretation. */
        if(js_is_array(ctx, argv[0])) {
          std::vector<JSPointData<float>> polygon;
          js_array_to(ctx, argv[0], polygon);
          moments = cv::moments(polygon, binaryImage);
        } else {
          moments = cv::moments(src, binaryImage);
        }

        moments_map["m00"] = moments.m00;
        moments_map["m10"] = moments.m10;
        moments_map["m01"] = moments.m01;
        moments_map["m20"] = moments.m20;
        moments_map["m11"] = moments.m11;
        moments_map["m02"] = moments.m02;
        moments_map["m30"] = moments.m30;
        moments_map["m21"] = moments.m21;
        moments_map["m12"] = moments.m12;
        moments_map["m03"] = moments.m03;
        moments_map["mu20"] = moments.mu20;
        moments_map["mu11"] = moments.mu11;
        moments_map["mu02"] = moments.mu02;
        moments_map["mu30"] = moments.mu30;
        moments_map["mu21"] = moments.mu21;
        moments_map["mu12"] = moments.mu12;
        moments_map["mu03"] = moments.mu03;
        moments_map["nu20"] = moments.nu20;
        moments_map["nu11"] = moments.nu11;
        moments_map["nu02"] = moments.nu02;
        moments_map["nu30"] = moments.nu30;
        moments_map["nu21"] = moments.nu21;
        moments_map["nu12"] = moments.nu12;
        moments_map["nu03"] = moments.nu03;

        ret = js_object_from(ctx, moments_map);
        break;
      }
    }
  } catch(const cv::Exception& e) { ret = js_cv_throw(ctx, e); }

  return ret;
}
enum {
  TRANSFORM_CONVERT_MAPS = 0,
  TRANSFORM_GET_AFFINE_TRANSFORM,
  TRANSFORM_GET_PERSPECTIVE_TRANSFORM,
  TRANSFORM_GET_RECT_SUB_PIX,
  TRANSFORM_GET_ROTATION_MATRIX2_D,
  TRANSFORM_GET_ROTATION_MATRIX2D_,
  TRANSFORM_INVERT_AFFINE_TRANSFORM,
  TRANSFORM_LINEAR_POLAR,
  TRANSFORM_LOG_POLAR,
  TRANSFORM_REMAP,
  TRANSFORM_RESIZE,
  TRANSFORM_WARP_AFFINE,
  TRANSFORM_WARP_PERSPECTIVE,
  TRANSFORM_WARP_POLAR,
};

/**
 * @brief Read a plain JS array of point-likes (cv.Point instances, or
 * {x,y} objects - anything js_point_read() accepts) into `out`.
 *
 * Returns false, leaving `out` untouched, if `value` isn't an array or any
 * element fails to parse as a point - js_cv_inputarray()'s own array
 * fallback treats a JS array as a flat list of scalars, not as a list of
 * points, so callers that want point-array support (e.g. getAffineTransform)
 * need this instead.
 */
static bool
js_read_point_array(JSContext* ctx, JSValueConst value, std::vector<cv::Point2f>& out) {
  if(!js_is_array(ctx, value))
    return false;

  int64_t len = js_array_length(ctx, value);

  if(len < 0)
    return false;

  out.resize(len);

  for(int64_t i = 0; i < len; i++) {
    JSValue item = JS_GetPropertyUint32(ctx, value, i);
    bool ok = js_point_read(ctx, item, &out[i]);
    JS_FreeValue(ctx, item);

    if(!ok)
      return false;
  }

  return true;
}

static JSValue
js_imgproc_transform(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSInputArray src;
  JSValue ret = JS_UNDEFINED;

  if(magic != TRANSFORM_GET_ROTATION_MATRIX2_D && magic != TRANSFORM_GET_ROTATION_MATRIX2D_)
    src = argc >= 1 ? js_cv_inputarray(ctx, argv[0]) : JSInputArray();

  try {
    switch(magic) {
      case TRANSFORM_CONVERT_MAPS: {
        JSInputArray map2 = js_cv_inputarray(ctx, argv[1]);
        JSInputOutputArray dstmap1 = js_cv_inputoutputarray(ctx, argv[2]);
        JSInputOutputArray dstmap2 = js_cv_inputoutputarray(ctx, argv[3]);
        int32_t dstmap1type;
        BOOL nninterpolation = FALSE;

        JS_ToInt32(ctx, &dstmap1type, argv[4]);

        if(argc > 5)
          nninterpolation = JS_ToBool(ctx, argv[5]);

        cv::convertMaps(src, map2, dstmap1, dstmap2, dstmap1type, nninterpolation);
        break;
      }

      case TRANSFORM_GET_AFFINE_TRANSFORM: {
        // getAffineTransform() requires exactly 3 CV_32F points - `src` (set
        // by the preamble above) and `dst` may come back CV_32S or CV_64F
        // (e.g. a plain Mat, or a PointVector's native int storage), so
        // convert in place when needed. A plain JS array of point-likes
        // isn't handled by js_cv_inputarray() at all (its array fallback
        // reads flat scalars, not points), so read those separately.
        JSInputArray dst = js_cv_inputarray(ctx, argv[1]);
        cv::Mat srcConverted, dstConverted;
        std::vector<cv::Point2f> srcPts, dstPts;

        if(js_read_point_array(ctx, argv[0], srcPts))
          src = srcPts;

        if(js_read_point_array(ctx, argv[1], dstPts))
          dst = dstPts;

        if(!js_is_noarray(src) && src.depth() != CV_32F) {
          src.getMat().convertTo(srcConverted, CV_32F);
          src = srcConverted;
        }

        if(!js_is_noarray(dst) && dst.depth() != CV_32F) {
          dst.getMat().convertTo(dstConverted, CV_32F);
          dst = dstConverted;
        }

        JSMatData mat = cv::getAffineTransform(src, dst);
        ret = js_mat_wrap(ctx, mat);
        break;
      }

      case TRANSFORM_GET_PERSPECTIVE_TRANSFORM: {
        int32_t solveMethod = cv::DECOMP_LU;
        JSMatData mat;

        if(argc > 2)
          JS_ToInt32(ctx, &solveMethod, argv[2]);

        if(JS_IsArray(ctx, argv[0])) {
          std::vector<JSPointData<float>> src, dst;

          js_array_to(ctx, argv[0], src);
          js_array_to(ctx, argv[1], dst);

          mat = cv::getPerspectiveTransform(src, dst, solveMethod);
        } else {
          JSInputArray dst = js_cv_inputarray(ctx, argv[1]);
          mat = cv::getPerspectiveTransform(src, dst, solveMethod);
        }

        ret = js_mat_wrap(ctx, mat);
        break;
      }

      case TRANSFORM_GET_RECT_SUB_PIX: {
        JSSizeData<int> patchSize;
        JSPointData<float> center;
        JSOutputArray patch = js_cv_outputarray(ctx, argv[3]);
        int32_t patchType = -1;

        js_size_read(ctx, argv[1], &patchSize);
        js_point_read(ctx, argv[2], &center);

        if(argc > 4)
          JS_ToInt32(ctx, &patchType, argv[4]);

        cv::getRectSubPix(src, patchSize, center, patch, patchType);
        break;
      }

      case TRANSFORM_GET_ROTATION_MATRIX2_D: {
        JSPointData<float> center;
        double angle, scale;
        js_point_read(ctx, argv[0], &center);
        JS_ToFloat64(ctx, &angle, argv[1]);
        JS_ToFloat64(ctx, &scale, argv[2]);

        JSMatData mat = cv::getRotationMatrix2D(center, angle, scale);
        ret = js_mat_wrap(ctx, mat);
        break;
      }

      case TRANSFORM_GET_ROTATION_MATRIX2D_: {
        break;
      }

      case TRANSFORM_INVERT_AFFINE_TRANSFORM: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);

        cv::invertAffineTransform(src, dst);
        break;
      }

#ifdef HAVE_OPENCV_LINEARPOLAR
      case TRANSFORM_LINEAR_POLAR: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        JSPointData<float> center;
        double maxRadius;
        int32_t flags;

        js_point_read(ctx, argv[2], &center);
        JS_ToFloat64(ctx, &maxRadius, argv[3]);
        JS_ToInt32(ctx, &flags, argv[4]);

        cv::linearPolar(src, dst, center, maxRadius, flags);
        break;
      }
#endif

#ifdef HAVE_OPENCV_LOGPOLAR
      case TRANSFORM_LOG_POLAR: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        JSPointData<float> center;
        double M;
        int32_t flags;

        js_point_read(ctx, argv[2], &center);
        JS_ToFloat64(ctx, &M, argv[3]);
        JS_ToInt32(ctx, &flags, argv[4]);

        cv::logPolar(src, dst, center, M, flags);
        break;
      }
#endif

      case TRANSFORM_REMAP: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        JSInputArray map1 = js_cv_inputarray(ctx, argv[2]);
        JSInputArray map2 = js_cv_inputarray(ctx, argv[3]);
        int32_t interpolation, borderMode = cv::BORDER_CONSTANT;
        JSColorData<double> borderValue;

        JS_ToInt32(ctx, &interpolation, argv[4]);

        if(argc > 5)
          JS_ToInt32(ctx, &borderMode, argv[5]);

        if(argc > 6)
          js_color_read(ctx, argv[6], &borderValue);

        cv::remap(src, dst, map1, map2, interpolation, borderMode, cv::Scalar(borderValue));
        break;
      }

      case TRANSFORM_RESIZE: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        JSSizeData<int> dsize;
        double fx = 0, fy = 0;
        int32_t interpolation = cv::INTER_LINEAR;

        js_size_read(ctx, argv[2], &dsize);

        if(argc > 3)
          JS_ToFloat64(ctx, &fx, argv[3]);

        if(argc > 4)
          JS_ToFloat64(ctx, &fy, argv[4]);

        /* if(!js_size_read(ctx, argv[2], &dsize) && fx > 0 && fy > 0) {
           dsize.width = fx * src->cols;
           dsize.height = fy * src->rows;
         }*/

        if(argc > 5)
          JS_ToInt32(ctx, &interpolation, argv[5]);

        cv::resize(src, dst, dsize, fx, fy, interpolation);
        break;
      }

      case TRANSFORM_WARP_AFFINE: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        JSInputArray M = js_cv_inputarray(ctx, argv[2]);
        JSSizeData<int> dsize;
        int32_t flags = cv::INTER_LINEAR, borderMode = cv::BORDER_CONSTANT;
        JSColorData<double> borderValue;

        js_size_read(ctx, argv[3], &dsize);
        if(argc > 4)
          JS_ToInt32(ctx, &flags, argv[4]);
        if(argc > 5)
          JS_ToInt32(ctx, &borderMode, argv[5]);
        if(argc > 6)
          js_color_read(ctx, argv[6], &borderValue);

        cv::warpAffine(src, dst, M, dsize, flags, borderMode, cv::Scalar(borderValue));
        break;
      }

      case TRANSFORM_WARP_PERSPECTIVE: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        JSInputArray M = js_cv_inputarray(ctx, argv[2]);
        JSSizeData<int> dsize;
        int32_t flags = cv::INTER_LINEAR, borderMode = cv::BORDER_CONSTANT;
        JSColorData<double> borderValue;

        js_size_read(ctx, argv[3], &dsize);
        if(argc > 4)
          JS_ToInt32(ctx, &flags, argv[4]);
        if(argc > 5)
          JS_ToInt32(ctx, &borderMode, argv[5]);
        if(argc > 6)
          js_color_read(ctx, argv[6], &borderValue);

        cv::warpPerspective(src, dst, M, dsize, flags, borderMode, cv::Scalar(borderValue));
        break;
      }

      case TRANSFORM_WARP_POLAR: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        JSSizeData<int> dsize;
        JSPointData<float> center;
        double maxRadius;
        int32_t flags;

        js_size_read(ctx, argv[2], &dsize);
        js_point_read(ctx, argv[3], &center);
        JS_ToFloat64(ctx, &maxRadius, argv[4]);
        JS_ToInt32(ctx, &flags, argv[5]);

        cv::warpPolar(src, dst, dsize, center, maxRadius, flags);
        break;
      }
    }
  } catch(const cv::Exception& e) { ret = js_cv_throw(ctx, e); }

  return ret;
}

enum {
  FILTER_BOX_FILTER = 0,
  FILTER_BUILD_PYRAMID,
  FILTER_FILTER2_D,
  FILTER_GAUSSIAN_BLUR,
  FILTER_GET_DERIV_KERNELS,
  FILTER_GET_GABOR_KERNEL,
  FILTER_GET_GAUSSIAN_KERNEL,
  FILTER_GET_STRUCTURING_ELEMENT,
  FILTER_LAPLACIAN,
  FILTER_MEDIAN_BLUR,
  FILTER_MORPHOLOGY_DEFAULT_BORDER_VALUE,
  FILTER_MORPHOLOGY_EX,
  FILTER_PYR_DOWN,
  FILTER_PYR_MEAN_SHIFT_FILTERING,
  FILTER_PYR_UP,
  FILTER_SCHARR,
  FILTER_SEP_FILTER2_D,
  FILTER_SOBEL,
  FILTER_SPATIAL_GRADIENT,
  FILTER_SQR_BOX_FILTER,
  FILTER_STACK_BLUR,
};

static JSValue
js_imgproc_filter(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSInputOutputArray src;
  JSValue ret = JS_UNDEFINED;

  if(magic != FILTER_GET_GABOR_KERNEL && magic != FILTER_GET_GAUSSIAN_KERNEL && magic != FILTER_GET_STRUCTURING_ELEMENT)
    src = argc >= 1 ? js_cv_inputoutputarray(ctx, argv[0]) : cv::noArray();

  try {
    switch(magic) {

      case FILTER_BOX_FILTER: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        int32_t ddepth;
        JSSizeData<int> ksize;
        JSPointData<int> anchor{-1, -1};
        BOOL normalize = TRUE;
        int32_t borderType = cv::BORDER_DEFAULT;

        JS_ToInt32(ctx, &ddepth, argv[2]);
        js_size_read(ctx, argv[3], &ksize);

        if(!(argc >= 5 && js_point_read(ctx, argv[4], &anchor)))
          anchor = JSPointData<int>(-1, -1);
        if(argc > 5)
          normalize = JS_ToBool(ctx, argv[5]);
        if(argc > 6)
          JS_ToInt32(ctx, &borderType, argv[6]);
        cv::boxFilter(src, dst, ddepth, ksize, anchor, normalize, borderType);
        break;
      }

      case FILTER_BUILD_PYRAMID: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        int32_t maxlevel, borderType = cv::BORDER_DEFAULT;

        JS_ToInt32(ctx, &maxlevel, argv[2]);
        if(argc > 3)
          JS_ToInt32(ctx, &borderType, argv[3]);
        cv::buildPyramid(src, dst, maxlevel, borderType);
        break;
      }

        /*case FILTER_DILATE: {
                JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
                JSInputArray kernel = js_cv_inputarray(ctx, argv[2]);
                JSPointData<int> anchor;
                int32_t iterations = 1, borderType = cv::BORDER_CONSTANT;
                JSColorData<double> borderValue;
                if(!(argc >= 4 && js_point_read(ctx, argv[3], &anchor)))
                  anchor = JSPointData<int>(-1, -1);
                if(argc > 4)
                  JS_ToInt32(ctx, &iterations, argv[4]);
                if(argc > 5)
                  JS_ToInt32(ctx, &borderType, argv[5]);
                if(argc > 6)
                  js_color_read(ctx, argv[6], &borderValue);

                cv::dilate(src, dst, kernel, anchor, iterations, borderType, cv::Scalar(borderValue));
                break;
              }*/

        /*case FILTER_ERODE: {
            JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
            JSInputArray kernel = js_cv_inputarray(ctx, argv[2]);
            JSPointData<int> anchor;
            int32_t iterations = 1, borderType = cv::BORDER_CONSTANT;
            JSColorData<double> borderValue;
            if(!(argc >= 4 && js_point_read(ctx, argv[3], &anchor)))
              anchor = JSPointData<int>(-1, -1);
            if(argc > 4)
              JS_ToInt32(ctx, &iterations, argv[4]);
            if(argc > 5)
              JS_ToInt32(ctx, &borderType, argv[5]);
            if(argc > 6)
              js_color_read(ctx, argv[6], &borderValue);

            cv::erode(src, dst, kernel, anchor, iterations, borderType,
            cv::Scalar(borderValue));
            break;
          }*/

      case FILTER_FILTER2_D: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        int32_t ddepth;
        JSInputArray kernel = js_cv_inputarray(ctx, argv[3]);
        JSPointData<int> anchor;
        double delta = 0;
        int32_t borderType = cv::BORDER_CONSTANT;
        JS_ToInt32(ctx, &ddepth, argv[2]);

        if(!(argc >= 5 && js_point_read(ctx, argv[4], &anchor)))
          anchor = JSPointData<int>(-1, -1);

        if(argc > 5)
          JS_ToFloat64(ctx, &delta, argv[5]);

        if(argc > 6)
          JS_ToInt32(ctx, &borderType, argv[6]);

        cv::filter2D(src, dst, ddepth, kernel, anchor, delta, borderType);
        break;
      }

      case FILTER_GAUSSIAN_BLUR: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        JSSizeData<int> ksize;
        double sigmaX, sigmaY = 0;
        int32_t borderType = cv::BORDER_DEFAULT;
        js_size_read(ctx, argv[2], &ksize);
        JS_ToFloat64(ctx, &sigmaX, argv[3]);

        if(argc > 4)
          JS_ToFloat64(ctx, &sigmaY, argv[4]);

        if(argc > 5)
          JS_ToInt32(ctx, &borderType, argv[5]);

        cv::GaussianBlur(src, dst, ksize, sigmaX, sigmaY, borderType);
        break;
      }

      case FILTER_GET_DERIV_KERNELS: {
        JSInputOutputArray ky = js_cv_inputoutputarray(ctx, argv[1]);
        int32_t dx, dy, ksize, ktype = CV_32F;
        BOOL normalize = FALSE;

        JS_ToInt32(ctx, &dx, argv[2]);
        JS_ToInt32(ctx, &dy, argv[3]);

        JS_ToInt32(ctx, &ksize, argv[4]);
        if(argc > 5)
          normalize = JS_ToBool(ctx, argv[5]);

        if(argc > 6)
          JS_ToInt32(ctx, &ktype, argv[6]);

        cv::getDerivKernels(src, ky, dx, dy, ksize, normalize, ktype);
        break;
      }

      case FILTER_GET_GABOR_KERNEL: {
        JSSizeData<int> ksize;
        double sigma, theta, lambd, gamma, psi = CV_PI * 0.5;
        int32_t ktype = CV_64F;
        js_size_read(ctx, argv[0], &ksize);
        JS_ToFloat64(ctx, &sigma, argv[1]);
        JS_ToFloat64(ctx, &theta, argv[2]);
        JS_ToFloat64(ctx, &lambd, argv[3]);
        JS_ToFloat64(ctx, &gamma, argv[4]);

        if(argc > 5)
          JS_ToFloat64(ctx, &psi, argv[5]);

        if(argc > 6)
          JS_ToInt32(ctx, &ktype, argv[6]);

        ret = js_mat_wrap(ctx, cv::getGaborKernel(ksize, sigma, theta, lambd, gamma, psi, ktype));
        break;
      }

      case FILTER_GET_GAUSSIAN_KERNEL: {
        int32_t ksize, ktype = CV_64F;
        double sigma;
        JS_ToInt32(ctx, &ksize, argv[0]);
        JS_ToFloat64(ctx, &sigma, argv[1]);

        if(argc > 2)
          JS_ToInt32(ctx, &ktype, argv[2]);

        ret = js_mat_wrap(ctx, cv::getGaussianKernel(ksize, sigma, ktype));
        break;
      }

      case FILTER_GET_STRUCTURING_ELEMENT: {
        int32_t shape;
        JSSizeData<int> ksize;
        JSPointData<int> anchor;
        JS_ToInt32(ctx, &shape, argv[0]);
        js_size_read(ctx, argv[1], &ksize);

        if(!(argc >= 3 && js_point_read(ctx, argv[2], &anchor)))
          anchor = JSPointData<int>(-1, -1);

        ret = js_mat_wrap(ctx, cv::getStructuringElement(shape, ksize, anchor));
        break;
      }

      case FILTER_LAPLACIAN: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        int32_t ddepth, ksize = 1, borderType = cv::BORDER_DEFAULT;
        double scale = 1, delta = 0;

        JS_ToInt32(ctx, &ddepth, argv[2]);

        if(argc > 3)
          JS_ToInt32(ctx, &ksize, argv[3]);
        if(argc > 4)
          JS_ToFloat64(ctx, &scale, argv[4]);
        if(argc > 5)
          JS_ToFloat64(ctx, &delta, argv[5]);
        if(argc > 6)
          JS_ToInt32(ctx, &borderType, argv[6]);

        cv::Laplacian(src, dst, ddepth, ksize, scale, delta, borderType);
        break;
      }

      case FILTER_MEDIAN_BLUR: {
        break;
      }

      case FILTER_MORPHOLOGY_DEFAULT_BORDER_VALUE: {
        break;
      }

      case FILTER_MORPHOLOGY_EX: {
        break;
      }

      case FILTER_PYR_DOWN: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        JSSizeData<int> dstsize;
        int32_t borderType = cv::BORDER_DEFAULT;

        if(argc > 2)
          js_size_read(ctx, argv[2], &dstsize);
        if(argc > 3)
          JS_ToInt32(ctx, &borderType, argv[3]);

        cv::pyrDown(src, dst, dstsize, borderType);
        break;
      }

      case FILTER_PYR_MEAN_SHIFT_FILTERING: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        double sp, sr;
        int32_t maxLevel = 1;

        JS_ToFloat64(ctx, &sp, argv[2]);
        JS_ToFloat64(ctx, &sr, argv[3]);

        if(argc > 4)
          JS_ToInt32(ctx, &maxLevel, argv[4]);

        cv::pyrMeanShiftFiltering(src, dst, sp, sr, maxLevel);
        break;
      }

      case FILTER_PYR_UP: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        JSSizeData<int> dstsize;
        int32_t borderType = cv::BORDER_DEFAULT;

        if(argc > 2)
          js_size_read(ctx, argv[2], &dstsize);
        if(argc > 3)
          JS_ToInt32(ctx, &borderType, argv[3]);

        cv::pyrUp(src, dst, dstsize, borderType);
        break;
      }

      case FILTER_SCHARR: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        int32_t ddepth, dx, dy, borderType = cv::BORDER_DEFAULT;
        double scale = 1, delta = 0;

        JS_ToInt32(ctx, &ddepth, argv[2]);
        JS_ToInt32(ctx, &dx, argv[3]);
        JS_ToInt32(ctx, &dy, argv[4]);

        if(argc > 5)
          JS_ToFloat64(ctx, &scale, argv[5]);
        if(argc > 6)
          JS_ToFloat64(ctx, &delta, argv[6]);
        if(argc > 7)
          JS_ToInt32(ctx, &borderType, argv[7]);

        cv::Scharr(src, dst, ddepth, dx, dy, scale, delta, borderType);
        break;
      }

      case FILTER_SEP_FILTER2_D: {
        break;
      }

      case FILTER_SOBEL: {
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);
        int32_t ddepth, dx, dy, ksize = 3, borderType = cv::BORDER_DEFAULT;

        JS_ToInt32(ctx, &ddepth, argv[2]);
        JS_ToInt32(ctx, &dx, argv[3]);
        JS_ToInt32(ctx, &dy, argv[4]);

        if(argc > 5)
          JS_ToInt32(ctx, &ksize, argv[5]);

        if(argc > 6)
          JS_ToInt32(ctx, &borderType, argv[6]);

        cv::Sobel(src, dst, ddepth, dx, dy, ksize, borderType);
        break;
      }

      case FILTER_SPATIAL_GRADIENT: {
        int32_t ksize = 3, borderType = cv::BORDER_DEFAULT;
        JSInputOutputArray dx = js_cv_inputoutputarray(ctx, argv[1]);
        JSInputOutputArray dy = js_cv_inputoutputarray(ctx, argv[2]);

        if(argc > 3)
          JS_ToInt32(ctx, &ksize, argv[3]);

        if(argc > 4)
          JS_ToInt32(ctx, &borderType, argv[4]);

        cv::spatialGradient(src, dx, dy, ksize, borderType);
        break;
      }

      case FILTER_SQR_BOX_FILTER: {
        int32_t ddepth = 3, borderType = cv::BORDER_DEFAULT;
        cv::Size ksize;
        cv::Point anchor(-1, -1);
        BOOL normalize = TRUE;
        JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);

        if(argc > 2)
          JS_ToInt32(ctx, &ddepth, argv[2]);

        if(argc > 3)
          js_size_read(ctx, argv[3], &ksize);

        if(argc > 4)
          js_point_read(ctx, argv[4], &anchor);

        if(argc > 5)
          normalize = JS_ToBool(ctx, argv[5]);

        if(argc > 6)
          JS_ToInt32(ctx, &borderType, argv[6]);

        cv::sqrBoxFilter(src, dst, ddepth, ksize, anchor, normalize, borderType);
        break;
      }

      case FILTER_STACK_BLUR: {
        break;
      }
    }
  } catch(const cv::Exception& e) { ret = js_cv_throw(ctx, e); }

  return ret;
}
enum {
  SHAPE_APPROX_POLY_DP = 0,
  SHAPE_ARC_LENGTH,
  SHAPE_CONNECTED_COMPONENTS,
  SHAPE_CONNECTED_COMPONENTS_WITH_STATS,
  SHAPE_CONTOUR_AREA,
  SHAPE_CONVEX_HULL,
  SHAPE_CONVEXITY_DEFECTS,
  SHAPE_CREATE_GENERALIZED_HOUGH_BALLARD,
  SHAPE_CREATE_GENERALIZED_HOUGH_GUIL,
  SHAPE_FIT_ELLIPSE,
  SHAPE_FIT_ELLIPSE_AMS,
  SHAPE_FIT_ELLIPSE_DIRECT,
  SHAPE_FIT_LINE,
  SHAPE_INTERSECT_CONVEX_CONVEX,
  SHAPE_IS_CONTOUR_CONVEX,
  SHAPE_MATCH_SHAPES,
  SHAPE_MIN_AREA_RECT,
  SHAPE_MIN_ENCLOSING_CIRCLE,
  SHAPE_MIN_ENCLOSING_TRIANGLE,
  SHAPE_BOX_POINTS,
  SHAPE_ROTATED_RECTANGLE_INTERSECTION,
  SHAPE_HU_MOMENTS,
};

static JSValue
js_imgproc_shape(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSInputOutputArray src;
  JSValue ret = JS_UNDEFINED;
  /* Must outlive `src` below - js_shape_inputoutputarray() converts a
   * CV_64F source (e.g. a cv.Contour's own storage) into this Mat and
   * returns a view over it, so it has to stay alive for as long as `src` is
   * still in use, i.e. for the rest of this function call. */
  cv::Mat converted;

  if(magic < SHAPE_BOX_POINTS && argc > 0)
    src = js_shape_inputoutputarray(ctx, argv[0], converted);

  try {
    switch(magic) {
      case SHAPE_APPROX_POLY_DP: {
        double epsilon;
        BOOL closed = argc > 2 ? JS_ToBool(ctx, argv[3]) : FALSE;
        JS_ToFloat64(ctx, &epsilon, argv[2]);

        JSInputOutputArray approxCurve = js_cv_inputoutputarray(ctx, argv[1]);
        cv::approxPolyDP(src, approxCurve, epsilon, closed);
        break;
      }

      case SHAPE_ARC_LENGTH: {
        BOOL closed = JS_ToBool(ctx, argv[1]);
        double length = cv::arcLength(src, closed);

        ret = JS_NewFloat64(ctx, length);
        break;
      }

      case SHAPE_CONNECTED_COMPONENTS: {
        JSInputOutputArray labels = js_cv_inputoutputarray(ctx, argv[1]);
        int32_t connectivity = 8, ltype = CV_32S, ccltype = cv::CCL_DEFAULT;

        if(argc > 2)
          JS_ToInt32(ctx, &connectivity, argv[2]);
        if(argc > 3)
          JS_ToInt32(ctx, &ltype, argv[3]);
        if(argc > 4)
          JS_ToInt32(ctx, &ccltype, argv[4]);

        // XXX: overload
        ret = JS_NewInt32(ctx, cv::connectedComponents(src, labels, connectivity, ltype, ccltype));
        break;
      }

      case SHAPE_CONNECTED_COMPONENTS_WITH_STATS: {
        JSInputOutputArray labels = js_cv_inputoutputarray(ctx, argv[1]);
        JSInputOutputArray stats = js_cv_inputoutputarray(ctx, argv[2]);
        JSInputOutputArray centroids = js_cv_inputoutputarray(ctx, argv[3]);
        int32_t connectivity = 8, ltype = CV_32S, ccltype = cv::CCL_DEFAULT;

        if(argc > 4)
          JS_ToInt32(ctx, &connectivity, argv[4]);
        if(argc > 5)
          JS_ToInt32(ctx, &ltype, argv[5]);
        if(argc > 6)
          JS_ToInt32(ctx, &ccltype, argv[6]);

        // XXX: overload
        ret = JS_NewInt32(ctx, cv::connectedComponentsWithStats(src, labels, stats, centroids, connectivity, ltype, ccltype));
        break;
      }

      case SHAPE_CONTOUR_AREA: {
        BOOL oriented = argc > 1 ? JS_ToBool(ctx, argv[1]) : FALSE;

        // `src` (built by the preamble above) already handles Mat,
        // PointVector, and cv.Contour (converted to CV_32F) uniformly.
        ret = JS_NewFloat64(ctx, cv::contourArea(src, oriented));
        break;
      }

      case SHAPE_CONVEX_HULL: {
        JSInputOutputArray hull = js_cv_inputoutputarray(ctx, argv[1]);
        BOOL clockwise = FALSE, returnPoints = TRUE;

        if(argc > 2)
          clockwise = JS_ToBool(ctx, argv[2]);

        if(argc > 3)
          returnPoints = JS_ToBool(ctx, argv[3]);

        cv::convexHull(src, hull, clockwise, returnPoints);
        break;
      }

      case SHAPE_CONVEXITY_DEFECTS: {
        cv::Mat convexhull_converted;
        JSInputOutputArray convexhull = js_shape_inputoutputarray(ctx, argv[1], convexhull_converted);
        JSInputOutputArray convexityDefects = js_cv_inputoutputarray(ctx, argv[2]);

        /* cv::convexityDefects() writes a CV_32SC4 Mat of Vec4i elements,
         * but its own row/col split of those elements is inconsistent
         * across OpenCV versions (Nx1 on 4.x, 1xN on the 5.0.0 geometry
         * module build linked here). Reshape by element count so the
         * result is always Nx4 single-channel CV_32S, matching opencv.js. */
        cv::Mat defects;
        cv::convexityDefects(src, convexhull, defects);
        defects.reshape(1, int(defects.total())).copyTo(convexityDefects);
        break;
      }

      case SHAPE_FIT_ELLIPSE: {
        JSRotatedRectData rr = cv::fitEllipse(src);
        ret = js_rotated_rect_new(ctx, rr);
        break;
      }

      case SHAPE_FIT_ELLIPSE_AMS: {
        JSRotatedRectData rr = cv::fitEllipseAMS(src);
        ret = js_rotated_rect_new(ctx, rr);
        break;
      }

      case SHAPE_FIT_ELLIPSE_DIRECT: {
        JSRotatedRectData rr = cv::fitEllipseDirect(src);
        ret = js_rotated_rect_new(ctx, rr);
        break;
      }

      case SHAPE_FIT_LINE: {
        JSInputOutputArray line = js_cv_inputoutputarray(ctx, argv[1]);
        int32_t dist_type;
        double param, reps, aeps;
        JS_ToInt32(ctx, &dist_type, argv[2]);
        JS_ToFloat64(ctx, &param, argv[3]);
        JS_ToFloat64(ctx, &reps, argv[4]);
        JS_ToFloat64(ctx, &aeps, argv[5]);

        cv::fitLine(src, line, dist_type, param, reps, aeps);
        break;
      }

      case SHAPE_INTERSECT_CONVEX_CONVEX: {
        cv::Mat p2_converted;
        JSInputOutputArray p2 = js_shape_inputoutputarray(ctx, argv[1], p2_converted);
        JSInputOutputArray p12 = js_cv_inputoutputarray(ctx, argv[2]);
        BOOL handleNested = TRUE;

        if(argc > 3)
          handleNested = JS_ToBool(ctx, argv[3]);

        ret = JS_NewFloat64(ctx, cv::intersectConvexConvex(src, p2, p12, handleNested));
        break;
      }

      case SHAPE_IS_CONTOUR_CONVEX: {
        ret = JS_NewBool(ctx, cv::isContourConvex(src));
        break;
      }

      case SHAPE_MATCH_SHAPES: {
        cv::Mat c2_converted;
        JSInputOutputArray c2 = js_shape_inputoutputarray(ctx, argv[1], c2_converted);
        int32_t method = -1;
        double parameter;

        JS_ToInt32(ctx, &method, argv[2]);
        JS_ToFloat64(ctx, &parameter, argv[3]);

        ret = JS_NewFloat64(ctx, cv::matchShapes(src, c2, method, parameter));
        break;
      }

      case SHAPE_MIN_AREA_RECT: {
        ret = js_rotated_rect_new(ctx, cv::minAreaRect(src));
        break;
      }

      case SHAPE_MIN_ENCLOSING_CIRCLE: {
        JSPointData<float> center;
        float radius;

        cv::minEnclosingCircle(src, center, radius);

        if(js_is_function(ctx, argv[1])) {
          JSValue point = js_point_new(ctx, center);
          JS_Call(ctx, argv[1], JS_NULL, 1, &point);
          JS_FreeValue(ctx, point);
        }

        if(js_is_function(ctx, argv[2])) {
          JSValue r = JS_NewFloat64(ctx, radius);
          JS_Call(ctx, argv[2], JS_NULL, 1, &r);
          JS_FreeValue(ctx, r);
        }

        /* opencv.js returns Circle {center, radius} directly. */
        ret = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, ret, "center", js_point_new(ctx, center));
        JS_SetPropertyStr(ctx, ret, "radius", JS_NewFloat64(ctx, radius));
        break;
      }

      case SHAPE_MIN_ENCLOSING_TRIANGLE: {
        JSInputOutputArray triangle = js_cv_inputoutputarray(ctx, argv[1]);

        ret = JS_NewFloat64(ctx, cv::minEnclosingTriangle(src, triangle));
        break;
      }

      case SHAPE_BOX_POINTS: {
        JSRotatedRectData* rr = js_rotated_rect_data2(ctx, argv[0]);

        if(argc < 2) {
          // opencv.js's cv.boxPoints(rotatedRect) takes no destination
          // argument and returns the 4x2 Mat directly - see BUGS:
          // boxpoints-single-arg-throws-missing-output-array.
          cv::Mat local;
          cv::boxPoints(*rr, local);
          ret = js_mat_wrap(ctx, local);
        } else if(auto* pv = JSVector<cv::Point>::fromJS(argv[1])) {
          // cv::boxPoints() always creates its output as a literal 4x2
          // matrix, which a std::vector<Point>-backed OutputArray (a
          // PointVector's storage) can't satisfy - see BUGS:
          // boxpoints-only-accepts-mat. Compute into a local Mat instead
          // and copy the 4 points across (same underlying float data, just
          // reshaped/rounded to int to match PointVector's element type).
          cv::Mat local;
          cv::boxPoints(*rr, local);

          pv->vec->resize(4);

          for(int i = 0; i < 4; i++)
            (*pv->vec)[i] = cv::Point(cvRound(local.at<float>(i, 0)), cvRound(local.at<float>(i, 1)));
        } else {
          JSInputOutputArray points = js_cv_inputoutputarray(ctx, argv[1]);

          cv::boxPoints(*rr, points);
        }
        break;
      }

      case SHAPE_HU_MOMENTS: {
        std::map<std::string, double> moments_map;
        js_object_to(ctx, argv[0], moments_map);

        cv::Moments moments(moments_map["m00"],
                            moments_map["m10"],
                            moments_map["m01"],
                            moments_map["m20"],
                            moments_map["m11"],
                            moments_map["m02"],
                            moments_map["m30"],
                            moments_map["m21"],
                            moments_map["m12"],
                            moments_map["m03"]);

        if(argc > 1) {
          // 2-arg form: HuMoments(moments, outputArray)
          // TODO: could optimize by creating a buffer view into the OutputArray
          // using JS_NewArrayBuffer with opaque set to the Mat's buffer pointer,
          // with a finalizer to release the originating Mat.buffer reference
          JSOutputArray hu_out = js_cv_outputarray(ctx, argv[1]);
          cv::HuMoments(moments, hu_out);
          ret = JS_DupValue(ctx, argv[1]);
        } else {
          // 1-arg form: HuMoments(moments) -> returns Float64Array(7)
          std::array<double, 7> hu;
          cv::HuMoments(moments, &hu[0]);
          ret = js_typedarray_from(ctx, hu.begin(), hu.end());
        }

        break;
      }

      case SHAPE_ROTATED_RECTANGLE_INTERSECTION: {
        cv::RotatedRect *r1, *r2;
        JSInputOutputArray intersectingRegion = js_cv_inputoutputarray(ctx, argv[2]);

        if(!(r1 = js_rotated_rect_data(argv[0])))
          return JS_ThrowTypeError(ctx, "argument 1 must be RotateRect");

        if(!(r2 = js_rotated_rect_data(argv[1])))
          return JS_ThrowTypeError(ctx, "argument 2 must be RotateRect");

        ret = JS_NewInt32(ctx, cv::rotatedRectangleIntersection(*r1, *r2, intersectingRegion));
        break;
      }

      case SHAPE_CREATE_GENERALIZED_HOUGH_BALLARD: {
        ret = js_generalized_hough_new(ctx, cv::createGeneralizedHoughBallard());
        break;
      }

      case SHAPE_CREATE_GENERALIZED_HOUGH_GUIL: {
        ret = js_generalized_hough_new(ctx, cv::createGeneralizedHoughGuil());
        break;
      }
    }
  }

  catch(const cv::Exception& e) {
    ret = js_cv_throw(ctx, e);
  }

  return ret;
}

enum {
  TRACK_CAMSHIFT = 0,
  TRACK_MEANSHIFT,
};

static JSValue
js_imgproc_track(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSValue ret = JS_UNDEFINED;
  JSInputArray probImage = js_cv_inputarray(ctx, argv[0]);
  JSRectData<double>* window;
  std::vector<double> crit;
  cv::TermCriteria criteria(cv::TermCriteria::COUNT + cv::TermCriteria::EPS, 10, 1.0);

  if(!(window = js_rect_data2(ctx, argv[1])))
    return JS_ThrowTypeError(ctx, "argument 2 must be Rect");

  if(argc >= 3) {
    js_array_to(ctx, argv[2], crit);

    if(crit.size() >= 3)
      criteria = cv::TermCriteria(int(crit[0]), int(crit[1]), crit[2]);
  }

  cv::Rect r(window->x, window->y, window->width, window->height);

  try {
    switch(magic) {
      case TRACK_CAMSHIFT: {
        JSRotatedRectData rr = cv::CamShift(probImage, r, criteria);

        *window = JSRectData<double>(r.x, r.y, r.width, r.height);

        JSValue results[2] = {js_rotated_rect_new(ctx, rr), js_rect_wrap(ctx, *window)};
        ret = js_array<JSValue>::from_sequence(ctx, &results[0], &results[2]);
        break;
      }

      case TRACK_MEANSHIFT: {
        int32_t n = cv::meanShift(probImage, r, criteria);

        *window = JSRectData<double>(r.x, r.y, r.width, r.height);

        JSValue results[2] = {JS_NewInt32(ctx, n), js_rect_wrap(ctx, *window)};
        ret = js_array<JSValue>::from_sequence(ctx, &results[0], &results[2]);
        break;
      }
    }
  }

  catch(const cv::Exception& e) {
    ret = js_cv_throw(ctx, e);
  }

  return ret;
}

// cv.calcOpticalFlowPyrLK(prevImg, nextImg, prevPts, nextPts, status, err
// [, winSize[, maxLevel[, criteria[, flags[, minEigThreshold]]]]]) -
// opencv.js's real call shape (js_optical_flow_lucas_kanade.html). See
// BUGS: opencvjs-video-tracking-module-unbound.
static JSValue
js_cv_calc_optical_flow_pyr_lk(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  if(argc < 6)
    return JS_ThrowTypeError(ctx, "calcOpticalFlowPyrLK expects (prevImg, nextImg, prevPts, nextPts, status, err[, winSize[, maxLevel[, criteria[, flags[, minEigThreshold]]]]])");

  JSInputArray prevImg = js_cv_inputarray(ctx, argv[0]);
  JSInputArray nextImg = js_cv_inputarray(ctx, argv[1]);
  JSInputArray prevPts = js_cv_inputarray(ctx, argv[2]);
  JSInputOutputArray nextPts = js_cv_inputoutputarray(ctx, argv[3]);
  JSOutputArray status = js_cv_outputarray(ctx, argv[4]);
  JSOutputArray err = js_cv_outputarray(ctx, argv[5]);
  JSSizeData<int> winSize(21, 21);
  int32_t maxLevel = 3;
  cv::TermCriteria criteria(cv::TermCriteria::COUNT + cv::TermCriteria::EPS, 30, 0.01);
  int32_t flags = 0;
  double minEigThreshold = 1e-4;
  std::vector<double> crit;

  if(argc > 6)
    js_size_read(ctx, argv[6], &winSize);

  if(argc > 7)
    JS_ToInt32(ctx, &maxLevel, argv[7]);

  if(argc > 8 && js_array_to(ctx, argv[8], crit) != -1 && crit.size() >= 3)
    criteria = cv::TermCriteria(int(crit[0]), int(crit[1]), crit[2]);

  if(argc > 9)
    JS_ToInt32(ctx, &flags, argv[9]);

  if(argc > 10)
    JS_ToFloat64(ctx, &minEigThreshold, argv[10]);

  try {
    cv::calcOpticalFlowPyrLK(prevImg, nextImg, prevPts, nextPts, status, err, winSize, maxLevel, criteria, flags, minEigThreshold);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

// cv.calcOpticalFlowFarneback(prev, next, flow, pyr_scale, levels,
// winsize, iterations, poly_n, poly_sigma, flags) - opencv.js's real call
// shape (js_optical_flow_dense.html). See BUGS:
// opencvjs-video-tracking-module-unbound.
static JSValue
js_cv_calc_optical_flow_farneback(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  if(argc < 10)
    return JS_ThrowTypeError(ctx, "calcOpticalFlowFarneback expects (prev, next, flow, pyr_scale, levels, winsize, iterations, poly_n, poly_sigma, flags)");

  JSInputArray prev = js_cv_inputarray(ctx, argv[0]);
  JSInputArray next = js_cv_inputarray(ctx, argv[1]);
  JSInputOutputArray flow = js_cv_inputoutputarray(ctx, argv[2]);
  double pyr_scale, poly_sigma;
  int32_t levels, winsize, iterations, poly_n, flags;

  JS_ToFloat64(ctx, &pyr_scale, argv[3]);
  JS_ToInt32(ctx, &levels, argv[4]);
  JS_ToInt32(ctx, &winsize, argv[5]);
  JS_ToInt32(ctx, &iterations, argv[6]);
  JS_ToInt32(ctx, &poly_n, argv[7]);
  JS_ToFloat64(ctx, &poly_sigma, argv[8]);
  JS_ToInt32(ctx, &flags, argv[9]);

  try {
    cv::calcOpticalFlowFarneback(prev, next, flow, pyr_scale, levels, winsize, iterations, poly_n, poly_sigma, flags);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

const JSCFunctionListEntry js_imgproc_static_funcs[] = {
    JS_CFUNC_MAGIC_DEF("CamShift", 3, js_imgproc_track, TRACK_CAMSHIFT),
    JS_CFUNC_MAGIC_DEF("meanShift", 3, js_imgproc_track, TRACK_MEANSHIFT),
    JS_CFUNC_DEF("calcOpticalFlowPyrLK", 6, js_cv_calc_optical_flow_pyr_lk),
    JS_CFUNC_DEF("calcOpticalFlowFarneback", 10, js_cv_calc_optical_flow_farneback),
    JS_CFUNC_DEF("HoughLines", 5, js_cv_hough_lines),
#ifdef HAVE_APPROX_POLY_N
    JS_CFUNC_DEF("approxPolyN", 3, js_cv_approx_poly_n),
#endif
    JS_CFUNC_DEF("HoughLinesP", 5, js_cv_hough_lines_p),
    JS_CFUNC_DEF("HoughCircles", 5, js_cv_hough_circles),

    /* Feature Detection */
    JS_CFUNC_DEF("Canny", 4, js_cv_canny),
    JS_CFUNC_DEF("cornerHarris", 5, js_cv_corner_harris),
    JS_CFUNC_DEF("goodFeaturesToTrack", 5, js_cv_good_features_to_track),
    JS_CFUNC_DEF("lineSegmentDetector", 2, js_cv_lsd),

    /* Histograms */
    JS_CFUNC_DEF("calcHist", 8, js_cv_calc_hist),
    JS_CFUNC_DEF("calcBackProject", 5, js_cv_calc_back_project),
    JS_CFUNC_DEF("matchTemplate", 4, js_cv_match_template),
    JS_CFUNC_DEF("equalizeHist", 2, js_cv_equalize_hist),

    /* Color Space Conversions */
    JS_CFUNC_MAGIC_DEF("cvtColor", 3, js_cv_cvt_color, CONVERT_COLOR),
    JS_CFUNC_MAGIC_DEF("cvtColorTwoPlane", 4, js_cv_cvt_color, CONVERT_COLOR_TWOPLANE),
    JS_CFUNC_MAGIC_DEF("demosaicing", 3, js_cv_cvt_color, CONVERT_DEMOSAICING),

    /*Motion Analysis and Object Tracking */
    JS_CFUNC_MAGIC_DEF("accumulate", 2, js_imgproc_motion, MOTION_ACCUMULATE),
    JS_CFUNC_MAGIC_DEF("accumulateProduct", 3, js_imgproc_motion, MOTION_ACCUMULATE_PRODUCT),
    JS_CFUNC_MAGIC_DEF("accumulateSquare", 2, js_imgproc_motion, MOTION_ACCUMULATE_SQUARE),
    JS_CFUNC_MAGIC_DEF("accumulateWeighted", 3, js_imgproc_motion, MOTION_ACCUMULATE_WEIGHTED),
    JS_CFUNC_MAGIC_DEF("createHanningWindow", 3, js_imgproc_motion, MOTION_CREATE_HANNING_WINDOW),
    JS_CFUNC_MAGIC_DEF("divSpectrums", 4, js_imgproc_motion, MOTION_DIV_SPECTRUMS),
    JS_CFUNC_MAGIC_DEF("phaseCorrelate", 2, js_imgproc_motion, MOTION_PHASE_CORRELATE),

    /* Miscellaneous Image Transformations */
    JS_CFUNC_MAGIC_DEF("adaptiveThreshold", 7, js_imgproc_misc, MISC_ADAPTIVE_THRESHOLD),
    JS_CFUNC_MAGIC_DEF("blendLinear", 5, js_imgproc_misc, MISC_BLEND_LINEAR),
    JS_CFUNC_MAGIC_DEF("distanceTransform", 5, js_imgproc_misc, MISC_DISTANCE_TRANSFORM),
    JS_CFUNC_MAGIC_DEF("floodFill", 3, js_imgproc_misc, MISC_FLOOD_FILL),
    JS_CFUNC_MAGIC_DEF("integral", 2, js_imgproc_misc, MISC_INTEGRAL),
    JS_CFUNC_DEF("threshold", 5, js_cv_threshold),

    /* Image Segmentation */
    JS_CFUNC_MAGIC_DEF("grabCut", 5, js_imgproc_misc, MISC_GRAB_CUT),
    JS_CFUNC_MAGIC_DEF("watershed", 2, js_imgproc_misc, MISC_WATERSHED),

    /* ColorMaps */
    JS_CFUNC_MAGIC_DEF("applyColorMap", 3, js_imgproc_misc, MISC_APPLY_COLORMAP),

    /* Geometric Image Transformations */
    JS_CFUNC_MAGIC_DEF("convertMaps", 5, js_imgproc_transform, TRANSFORM_CONVERT_MAPS),
    JS_CFUNC_MAGIC_DEF("getAffineTransform", 2, js_imgproc_transform, TRANSFORM_GET_AFFINE_TRANSFORM),
    JS_CFUNC_MAGIC_DEF("getPerspectiveTransform", 2, js_imgproc_transform, TRANSFORM_GET_PERSPECTIVE_TRANSFORM),
    JS_CFUNC_MAGIC_DEF("getRectSubPix", 4, js_imgproc_transform, TRANSFORM_GET_RECT_SUB_PIX),
    JS_CFUNC_MAGIC_DEF("getRotationMatrix2D", 3, js_imgproc_transform, TRANSFORM_GET_ROTATION_MATRIX2_D),
    // JS_CFUNC_MAGIC_DEF("getRotationMatrix2D_", 3, js_imgproc_transform,  TRANSFORM_GET_ROTATION_MATRIX2D_),
    JS_CFUNC_MAGIC_DEF("invertAffineTransform", 2, js_imgproc_transform, TRANSFORM_INVERT_AFFINE_TRANSFORM),
#ifdef HAVE_OPENCV_LINEARPOLAR
    JS_CFUNC_MAGIC_DEF("linearPolar", 5, js_imgproc_transform, TRANSFORM_LINEAR_POLAR),
#endif
#ifdef HAVE_OPENCV_LOGPOLAR
    JS_CFUNC_MAGIC_DEF("logPolar", 5, js_imgproc_transform, TRANSFORM_LOG_POLAR),
#endif
    JS_CFUNC_MAGIC_DEF("remap", 5, js_imgproc_transform, TRANSFORM_REMAP),
    JS_CFUNC_MAGIC_DEF("resize", 3, js_imgproc_transform, TRANSFORM_RESIZE),
    JS_CFUNC_MAGIC_DEF("warpAffine", 4, js_imgproc_transform, TRANSFORM_WARP_AFFINE),
    JS_CFUNC_MAGIC_DEF("warpPerspective", 4, js_imgproc_transform, TRANSFORM_WARP_PERSPECTIVE),
    JS_CFUNC_MAGIC_DEF("warpPolar", 6, js_imgproc_transform, TRANSFORM_WARP_POLAR),

    /* Image Filtering */
    JS_CFUNC_DEF("bilateralFilter", 5, js_cv_bilateral_filter),
    JS_CFUNC_DEF("blur", 3, js_cv_blur),
    JS_CFUNC_MAGIC_DEF("boxFilter", 1, js_imgproc_filter, FILTER_BOX_FILTER),
    JS_CFUNC_MAGIC_DEF("buildPyramid", 1, js_imgproc_filter, FILTER_BUILD_PYRAMID),
    JS_CFUNC_MAGIC_DEF("dilate", 3, js_cv_morphology, 0),
    JS_CFUNC_MAGIC_DEF("erode", 3, js_cv_morphology, 1),
    JS_CFUNC_MAGIC_DEF("filter2D", 1, js_imgproc_filter, FILTER_FILTER2_D),
    JS_CFUNC_DEF("GaussianBlur", 4, js_cv_gaussian_blur),
    JS_CFUNC_MAGIC_DEF("getDerivKernels", 1, js_imgproc_filter, FILTER_GET_DERIV_KERNELS),
    JS_CFUNC_MAGIC_DEF("getGaborKernel", 1, js_imgproc_filter, FILTER_GET_GABOR_KERNEL),
    JS_CFUNC_MAGIC_DEF("getGaussianKernel", 1, js_imgproc_filter, FILTER_GET_GAUSSIAN_KERNEL),
    JS_CFUNC_MAGIC_DEF("getStructuringElement", 1, js_imgproc_filter, FILTER_GET_STRUCTURING_ELEMENT),
    JS_CFUNC_MAGIC_DEF("Laplacian", 1, js_imgproc_filter, FILTER_LAPLACIAN),
    JS_CFUNC_DEF("medianBlur", 3, js_cv_median_blur),
    JS_CFUNC_MAGIC_DEF("morphologyDefaultBorderValue", 1, js_imgproc_filter, FILTER_MORPHOLOGY_DEFAULT_BORDER_VALUE),
    JS_CFUNC_DEF("morphologyEx", 4, js_cv_morphology_ex),
    JS_CFUNC_MAGIC_DEF("pyrDown", 1, js_imgproc_filter, FILTER_PYR_DOWN),
    JS_CFUNC_MAGIC_DEF("pyrMeanShiftFiltering", 1, js_imgproc_filter, FILTER_PYR_MEAN_SHIFT_FILTERING),
    JS_CFUNC_MAGIC_DEF("pyrUp", 1, js_imgproc_filter, FILTER_PYR_UP),
    JS_CFUNC_MAGIC_DEF("Scharr", 1, js_imgproc_filter, FILTER_SCHARR),
    JS_CFUNC_MAGIC_DEF("sepFilter2D", 1, js_imgproc_filter, FILTER_SEP_FILTER2_D),
    JS_CFUNC_MAGIC_DEF("Sobel", 1, js_imgproc_filter, FILTER_SOBEL),
    JS_CFUNC_MAGIC_DEF("spatialGradient", 1, js_imgproc_filter, FILTER_SPATIAL_GRADIENT),
    JS_CFUNC_MAGIC_DEF("sqrBoxFilter", 1, js_imgproc_filter, FILTER_SQR_BOX_FILTER),
    JS_CFUNC_MAGIC_DEF("stackBlur", 3, js_imgproc_filter, FILTER_STACK_BLUR),

    /* Structural Analysis and Shape Descriptors */
    JS_CFUNC_MAGIC_DEF("approxPolyDP", 1, js_imgproc_shape, SHAPE_APPROX_POLY_DP),
    JS_CFUNC_MAGIC_DEF("arcLength", 1, js_imgproc_shape, SHAPE_ARC_LENGTH),
    JS_CFUNC_DEF("boundingRect", 1, js_cv_bounding_rect),
    JS_CFUNC_MAGIC_DEF("boxPoints", 1, js_imgproc_shape, SHAPE_BOX_POINTS),
    JS_CFUNC_MAGIC_DEF("connectedComponents", 1, js_imgproc_shape, SHAPE_CONNECTED_COMPONENTS),
    JS_CFUNC_MAGIC_DEF("connectedComponentsWithStats", 1, js_imgproc_shape, SHAPE_CONNECTED_COMPONENTS_WITH_STATS),
    JS_CFUNC_MAGIC_DEF("contourArea", 1, js_imgproc_shape, SHAPE_CONTOUR_AREA),
    JS_CFUNC_MAGIC_DEF("convexHull", 1, js_imgproc_shape, SHAPE_CONVEX_HULL),
    JS_CFUNC_MAGIC_DEF("convexityDefects", 1, js_imgproc_shape, SHAPE_CONVEXITY_DEFECTS),
    JS_CFUNC_MAGIC_DEF("createGeneralizedHoughBallard", 0, js_imgproc_shape, SHAPE_CREATE_GENERALIZED_HOUGH_BALLARD),
    JS_CFUNC_MAGIC_DEF("createGeneralizedHoughGuil", 0, js_imgproc_shape, SHAPE_CREATE_GENERALIZED_HOUGH_GUIL),
    JS_CFUNC_DEF("findContours", 1, js_cv_find_contours),
    JS_CFUNC_MAGIC_DEF("fitEllipse", 1, js_imgproc_shape, SHAPE_FIT_ELLIPSE),
    JS_CFUNC_MAGIC_DEF("fitEllipseAMS", 1, js_imgproc_shape, SHAPE_FIT_ELLIPSE_AMS),
    JS_CFUNC_MAGIC_DEF("fitEllipseDirect", 1, js_imgproc_shape, SHAPE_FIT_ELLIPSE_DIRECT),
    JS_CFUNC_MAGIC_DEF("fitLine", 1, js_imgproc_shape, SHAPE_FIT_LINE),
    JS_CFUNC_MAGIC_DEF("HuMoments", 1, js_imgproc_shape, SHAPE_HU_MOMENTS),
    JS_CFUNC_MAGIC_DEF("intersectConvexConvex", 1, js_imgproc_shape, SHAPE_INTERSECT_CONVEX_CONVEX),
    JS_CFUNC_MAGIC_DEF("isContourConvex", 1, js_imgproc_shape, SHAPE_IS_CONTOUR_CONVEX),
    JS_CFUNC_MAGIC_DEF("matchShapes", 1, js_imgproc_shape, SHAPE_MATCH_SHAPES),
    JS_CFUNC_MAGIC_DEF("minAreaRect", 1, js_imgproc_shape, SHAPE_MIN_AREA_RECT),
    JS_CFUNC_MAGIC_DEF("minEnclosingCircle", 1, js_imgproc_shape, SHAPE_MIN_ENCLOSING_CIRCLE),
    JS_CFUNC_MAGIC_DEF("minEnclosingTriangle", 1, js_imgproc_shape, SHAPE_MIN_ENCLOSING_TRIANGLE),
    JS_CFUNC_MAGIC_DEF("moments", 1, js_imgproc_misc, MISC_MOMENTS),
    JS_CFUNC_DEF("pointPolygonTest", 2, js_cv_point_polygon_test),
    JS_CFUNC_MAGIC_DEF("rotatedRectangleIntersection", 1, js_imgproc_shape, SHAPE_ROTATED_RECTANGLE_INTERSECTION),

    /* Constants */
    JS_CV_CONSTANT(MORPH_RECT),
    JS_CV_CONSTANT(MORPH_CROSS),
    JS_CV_CONSTANT(MORPH_ELLIPSE),
    JS_CV_CONSTANT(MORPH_ERODE),
    JS_CV_CONSTANT(MORPH_DILATE),
    JS_CV_CONSTANT(MORPH_OPEN),
    JS_CV_CONSTANT(MORPH_CLOSE),
    JS_CV_CONSTANT(MORPH_GRADIENT),
    JS_CV_CONSTANT(MORPH_TOPHAT),
    JS_CV_CONSTANT(MORPH_BLACKHAT),
    JS_CV_CONSTANT(MORPH_HITMISS),

    /* matchTemplate() */
    JS_CV_CONSTANT(TM_SQDIFF),
    JS_CV_CONSTANT(TM_SQDIFF_NORMED),
    JS_CV_CONSTANT(TM_CCORR),
    JS_CV_CONSTANT(TM_CCORR_NORMED),
    JS_CV_CONSTANT(TM_CCOEFF),
    JS_CV_CONSTANT(TM_CCOEFF_NORMED),

    /* fitLine(), distanceTransform() */
    JS_CV_CONSTANT(DIST_USER),
    JS_CV_CONSTANT(DIST_L1),
    JS_CV_CONSTANT(DIST_L2),
    JS_CV_CONSTANT(DIST_C),
    JS_CV_CONSTANT(DIST_L12),
    JS_CV_CONSTANT(DIST_FAIR),
    JS_CV_CONSTANT(DIST_WELSCH),
    JS_CV_CONSTANT(DIST_HUBER),

    /* rotatedRectangleIntersection() */
    JS_CV_CONSTANT(INTERSECT_NONE),
    JS_CV_CONSTANT(INTERSECT_PARTIAL),
    JS_CV_CONSTANT(INTERSECT_FULL),

    /* grabCut() */
    JS_CV_CONSTANT(GC_BGD),
    JS_CV_CONSTANT(GC_EVAL),
    JS_CV_CONSTANT(GC_EVAL_FREEZE_MODEL),
    JS_CV_CONSTANT(GC_FGD),
    JS_CV_CONSTANT(GC_INIT_WITH_MASK),
    JS_CV_CONSTANT(GC_INIT_WITH_RECT),
    JS_CV_CONSTANT(GC_PR_BGD),
    JS_CV_CONSTANT(GC_PR_FGD),

    /* connectedComponents() */
    JS_CV_CONSTANT(CC_STAT_LEFT),
    JS_CV_CONSTANT(CC_STAT_TOP),
    JS_CV_CONSTANT(CC_STAT_WIDTH),
    JS_CV_CONSTANT(CC_STAT_HEIGHT),
    JS_CV_CONSTANT(CC_STAT_AREA),
    JS_CV_CONSTANT(CC_STAT_MAX),

    /* connectedComponentsWithStats() */
    JS_CV_CONSTANT(CCL_DEFAULT),
    JS_CV_CONSTANT(CCL_WU),
    JS_CV_CONSTANT(CCL_GRANA),
    JS_CV_CONSTANT(CCL_BOLELLI),
    JS_CV_CONSTANT(CCL_SAUF),
    JS_CV_CONSTANT(CCL_BBDT),
    JS_CV_CONSTANT(CCL_SPAGHETTI),
};

extern "C" int
js_imgproc_init(JSContext* ctx, JSModuleDef* m) {

  JS_NewClassID(&js_generalized_hough_class_id);
  JS_NewClass(JS_GetRuntime(ctx), js_generalized_hough_class_id, &js_generalized_hough_class);

  generalized_hough_proto = JS_NewObject(ctx);
  JS_SetPropertyFunctionList(ctx, generalized_hough_proto, js_generalized_hough_proto_funcs, countof(js_generalized_hough_proto_funcs));
  JS_SetClassProto(ctx, js_generalized_hough_class_id, generalized_hough_proto);

  generalized_hough_class = JS_NewCFunction2(ctx, js_generalized_hough_constructor, "GeneralizedHough", 0, JS_CFUNC_constructor, 0);
  /* set proto.constructor and ctor.prototype */
  JS_SetConstructor(ctx, generalized_hough_class, generalized_hough_proto);
  JS_SetPropertyFunctionList(ctx, generalized_hough_class, js_generalized_hough_static_funcs, countof(js_generalized_hough_static_funcs));

  if(m)
    JS_SetModuleExportList(ctx, m, js_imgproc_static_funcs, countof(js_imgproc_static_funcs));

  return 0;
}

extern "C" void
js_imgproc_export(JSContext* ctx, JSModuleDef* m) {
  JS_AddModuleExportList(ctx, m, js_imgproc_static_funcs, countof(js_imgproc_static_funcs));
}

#if defined(JS_CV_MODULE)
#define JS_INIT_MODULE VISIBLE js_init_module
#else
#define JS_INIT_MODULE js_init_module_imgproc
#endif

extern "C" JSModuleDef*
JS_INIT_MODULE(JSContext* ctx, const char* module_name) {
  JSModuleDef* m;

  if(!(m = JS_NewCModule(ctx, module_name, &js_imgproc_init)))
    return NULL;

  js_imgproc_export(ctx, m);
  return m;
}
