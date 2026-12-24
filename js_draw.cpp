#include "cutils.h"
#include "include/geometry.hpp"
#include "js_cv.hpp"
#include "include/js_array.hpp"
#include "js_line.hpp"
#include "js_mat.hpp"
#include "js_point.hpp"
#include "js_rect.hpp"
#include "js_rotated_rect.hpp"
#include "js_size.hpp"
#include "js_umat.hpp"
#include "js_keypoint.hpp"
#include "include/jsbindings.hpp"
#include "include/js_inputoutputarray.hpp"
#include <opencv2/features2d.hpp>
#include <opencv2/imgproc.hpp>
#include <quickjs.h>
#include "include/util.hpp"
#include <climits>
#include <stddef.h>
#include <array>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

extern "C" int js_draw_init(JSContext*, JSModuleDef*);

// opencv2/core.hpp (via opencv2/core/base.hpp) is where OpenCV's own
// generated opencv2/opencv_modules.hpp gets pulled in - on OpenCV builds
// that #define HAVE_OPENCV_FREETYPE there (see CMakeLists.txt), this must
// be included before the #ifdef below for that definition to be visible;
// the other opencv2/*.hpp includes above likely already pull it in
// transitively, but don't rely on that being incidental.
#include <opencv2/core.hpp>

#ifdef HAVE_OPENCV_FREETYPE
#include <opencv2/freetype.hpp>
#include "include/js_freetype_bitmap.hpp"
cv::Ptr<cv::freetype::FreeType2> freetype2 = nullptr;
std::string freetype2_face;
#ifdef HAVE_RAW_FREETYPE2
FreeTypeBitmapFont ft_bitmap_font;
#endif
#endif

extern "C" {

cv::Mat* dptr = 0;

static JSValue
js_draw_circle(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSInputOutputArray dst;
  JSPointData<double> point;
  cv::Scalar color;
  bool antialias = true;
  int i = 0, ret = -1, radius = 0, thickness = 1, line_type = cv::LINE_8, shift = 0;

  if(argc > i) {
    if(!js_is_noarray((dst = js_cv_inputoutputarray(ctx, argv[i]))))
      i++;
  } else
    dst = *dptr;

  if(js_is_noarray(dst))
    return JS_EXCEPTION;

  if(argc <= i)
    return JS_ThrowTypeError(ctx, "argument 2 must be a point");

  if(js_point_read(ctx, argv[i], &point)) {
    /*x = point.x;
    y = point.y;*/
    i++;
  } else {
    int32_t x, y;

    if(argc <= i + 1)
      return JS_ThrowTypeError(ctx, "argument 2 must be a point or x, y coordinates");

    JS_ToInt32(ctx, &x, argv[i]);
    JS_ToInt32(ctx, &y, argv[i + 1]);
    point.x = x;
    point.y = y;
    i += 2;
  }

  if(argc > i)
    js_value_to(ctx, argv[i++], radius);
  if(argc > i)
    js_color_read(ctx, argv[i++], &color);
  if(argc > i)
    js_value_to(ctx, argv[i++], thickness);

  if(argc > i) {
    if(JS_IsBool(argv[i])) {
      js_value_to(ctx, argv[i++], antialias);
      line_type = antialias ? cv::LINE_AA : cv::LINE_8;

    } else if(JS_IsNumber(argv[i])) {
      js_value_to(ctx, argv[i++], line_type);
    }
  }

  if(argc > i)
    JS_ToInt32(ctx, &shift, argv[i++]);

  try {
    cv::circle(dst, point, radius, color, thickness < 0 ? cv::FILLED : thickness, line_type, shift);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

static JSValue
js_draw_ellipse(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSInputOutputArray dst;
  int i = 0, ret = -1;
  JSPointData<double> center;
  JSSizeData<double> axes;
  double angle = 0, start_angle = 0, end_angle = 0;
  JSColorData<double> color;
  bool antialias = true;
  int thickness = 1;
  int line_type = cv::LINE_8, shift = 0;

  if(argc > i) {
    if(!js_is_noarray((dst = js_cv_inputoutputarray(ctx, argv[i]))))
      i++;
  } else
    dst = *dptr;

  if(js_is_noarray(dst))
    return JS_EXCEPTION;

  if(js_rect_read(ctx, argv[i], &center, &axes)) {
    center.x += axes.width / 2;
    center.y += axes.height / 2;
    i++;
  } else {
    if(js_point_read(ctx, argv[i], &center)) {
      i++;
    } else {
      JS_ToFloat64(ctx, &center.x, argv[i]);
      JS_ToFloat64(ctx, &center.y, argv[i + 1]);
      i += 2;
    }

    if(js_size_read(ctx, argv[i], &axes)) {
      i++;
    } else {
      JS_ToFloat64(ctx, &axes.width, argv[i]);
      JS_ToFloat64(ctx, &axes.height, argv[i + 1]);
      i += 2;
    }
  }

  if(argc > i)
    js_value_to(ctx, argv[i++], angle);

  if(argc > i)
    js_value_to(ctx, argv[i++], start_angle);

  if(argc > i)
    js_value_to(ctx, argv[i++], end_angle);

  if(argc > i)
    js_color_read(ctx, argv[i++], &color);

  if(argc > i)
    js_value_to(ctx, argv[i++], thickness);

  if(argc > i) {
    if(JS_IsBool(argv[i])) {
      js_value_to(ctx, argv[i++], antialias);
      line_type = antialias ? cv::LINE_AA : cv::LINE_8;
    } else if(JS_IsNumber(argv[i])) {
      js_value_to(ctx, argv[i++], line_type);
    }
  }

  if(argc > i)
    JS_ToInt32(ctx, &shift, argv[i++]);

  try {
    cv::ellipse(dst, center, axes, angle, start_angle, end_angle, cv::Scalar(color), thickness < 0 ? cv::FILLED : thickness, line_type, shift);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

/* opencv.js's second ellipse() overload (embind can't overload on
 * argument shape, so it's exposed under a separate JS name) - draws
 * directly from a RotatedRect, e.g. cv.fitEllipse()'s return value.
 * See BUGS: opencvjs-ellipse-rotatedrect-overload-missing. */
static JSValue
js_draw_ellipse1(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSInputOutputArray dst;
  int i = 0;
  JSRotatedRectData* box;
  JSColorData<double> color;
  int thickness = 1;
  int line_type = cv::LINE_8;

  if(argc > i) {
    if(!js_is_noarray((dst = js_cv_inputoutputarray(ctx, argv[i]))))
      i++;
  } else
    dst = *dptr;

  if(js_is_noarray(dst))
    return JS_EXCEPTION;

  if(!(box = js_rotated_rect_data2(ctx, argv[i++])))
    return JS_ThrowTypeError(ctx, "argument must be a RotatedRect");

  if(argc > i)
    js_color_read(ctx, argv[i++], &color);

  if(argc > i)
    js_value_to(ctx, argv[i++], thickness);

  if(argc > i)
    js_value_to(ctx, argv[i++], line_type);

  try {
    cv::ellipse(dst, *box, cv::Scalar(color), thickness, line_type);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

static JSValue
js_draw_contour(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSInputOutputArray dst;
  int i = 0, ret = -1;
  JSInputOutputArray contour;
  int32_t index = -1, line_type = cv::LINE_8;
  JSColorData<double> color;
  int thickness = 1;
  bool antialias = true;
  JSPointData<int> offset{0, 0};

  if(argc > i) {
    if(!js_is_noarray((dst = js_cv_inputoutputarray(ctx, argv[i]))))
      i++;
  } else
    dst = *dptr;

  if(js_is_noarray(dst))
    return JS_EXCEPTION;

  if(argc > i)
    contour = js_cv_inputoutputarray(ctx, argv[i++]);
  if(argc > i)
    js_color_read(ctx, argv[i++], &color);
  if(argc > i)
    js_value_to(ctx, argv[i++], thickness);
  if(argc > i)
    JS_ToInt32(ctx, &line_type, argv[i++]);
  if(argc > i)
    js_value_to(ctx, argv[i++], offset);

  std::cerr << "draw_contour() index=" << index << " thickness=" << thickness << std::endl;

  try {
    // drawContours() takes InputArrayOfArrays - wrap the single contour
    // (a Mat CV_32SC2 or a PointVector, zero-copy either way via getMat())
    // in a one-element vector<Mat> of Mat *headers* (no pixel-data copy).
    std::vector<cv::Mat> contours{contour.getMat()};
    cv::drawContours(dst, contours, index, cv::Scalar(color), thickness, line_type, cv::noArray(), INT_MAX, offset);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  std::cerr << "draw_contour() ret:" << ret << " color: " << cv::Scalar(color) << std::endl;
  return JS_UNDEFINED;
}

static bool js_poly_read(JSContext*, JSValueConst, std::vector<cv::Point>&);

/* plain JS array of contours (Mats or point arrays) to Mat headers/CV_32SC2 */
static bool
js_contour_list(JSContext* ctx, JSValueConst v, std::vector<cv::Mat>& out) {
  int64_t n = js_array_length(ctx, v);

  for(int64_t i = 0; i < n; i++) {
    JSValue e = JS_GetPropertyUint32(ctx, v, i);
    JSMatData* m = js_mat_data(e);
    std::vector<cv::Point> poly;

    if(m)
      out.push_back(*m);
    else if(js_poly_read(ctx, e, poly))
      out.push_back(cv::Mat(poly).clone());
    else {
      JS_FreeValue(ctx, e);
      return false;
    }

    JS_FreeValue(ctx, e);
  }

  return true;
}

static JSValue
js_draw_contours(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[0]);
  JSInputOutputArray contours;
  std::vector<cv::Mat> contour_list;
  int32_t index = -1, line_type = cv::LINE_8;
  cv::Scalar scalar;
  JSPointData<int> offset;
  std::vector<cv::Vec4i> hier;
  int32_t thickness = 1, maxLevel = INT_MAX;
  bool antialias = true;

  if(js_is_noarray(dst))
    return JS_EXCEPTION;

  if(argc < 4)
    return JS_ThrowTypeError(ctx, "drawContours(img, contours, contourIdx, color, thickness, lineType, hierarchy, maxLevel, offset)");

  if(JS_IsArray(ctx, argv[1])) {
    if(!js_contour_list(ctx, argv[1], contour_list))
      return JS_ThrowTypeError(ctx, "argument 2 must be an array of contours (CV_32SC2 Mat or array of points)");

    contours = JSInputOutputArray(contour_list);
  } else
    contours = js_cv_inputoutputarray(ctx, argv[1]);

  js_value_to(ctx, argv[2], index);

  js_color_read(ctx, argv[3], &scalar);

  if(argc > 4)
    js_value_to(ctx, argv[4], thickness);

  if(argc > 5)
    js_value_to(ctx, argv[5], line_type);

  if(argc > 6)
    js_array_to(ctx, argv[6], hier);

  if(argc > 7)
    js_value_to(ctx, argv[7], maxLevel);

  if(argc > 8)
    js_point_read<int>(ctx, argv[8], &offset);

  // std::cerr << "draw_contours() contours.length=" << contours.size() << " index=" << index << " thickness=" << thickness << std::endl;

  try {
    if(dst.isMat()) {
      cv::Mat& mref = dst.getMatRef();
      cv::drawContours(mref, contours, index, scalar, thickness, line_type, argc > 6 ? JSInputOutputArray(hier) : cv::noArray(), maxLevel, offset);
    } else if(dst.isUMat()) {
      cv::UMat& umref = dst.getUMatRef();
      cv::drawContours(umref, contours, index, scalar, thickness, line_type, argc > 6 ? JSInputOutputArray(hier) : cv::noArray(), maxLevel, offset);
    } else {
      cv::drawContours(dst, contours, index, scalar, thickness, line_type, argc > 6 ? JSInputOutputArray(hier) : cv::noArray(), maxLevel, offset);
    }
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  // std::cerr << "draw_contours() ret:" << ret << " color: " << cv::Scalar(color) << std::endl;

  return JS_UNDEFINED;
}

static JSValue
js_draw_line(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSInputOutputArray dst;
  int i = 0, ret = -1, ia;
  JSLineData<int> line(0, 0, 0, 0);
  JSColorData<uint8_t> color;
  cv::Scalar scalar;
  int thickness = 1;
  int32_t line_type = cv::LINE_8, shift = 0;

  if(argc > i) {
    if(!js_is_noarray((dst = js_cv_inputoutputarray(ctx, argv[i]))))
      i++;
  } else
    dst = *dptr;

  if(js_is_noarray(dst))
    return JS_EXCEPTION;

  if(!(ia = js_line_arg(ctx, argc - i, argv + i, line)))
    return JS_ThrowTypeError(ctx, "argument 2 must be a line");

  i += ia;

  if(argc > i) {
    js_color_read(ctx, argv[i], &color);
    i++;

    scalar[0] = color.arr[0];
    scalar[1] = color.arr[1];
    scalar[2] = color.arr[2];
    scalar[3] = color.arr[3];
  }

  if(argc > i)
    js_value_to(ctx, argv[i++], thickness);

  if(argc > i) {
    if(JS_IsBool(argv[i]))
      line_type = JS_ToBool(ctx, argv[i++]) ? cv::LINE_AA : cv::LINE_8;
    else
      JS_ToInt32(ctx, &line_type, argv[i++]);
  }

  if(argc > i)
    JS_ToInt32(ctx, &shift, argv[i++]);

  try {
    cv::line(dst, line.a, line.b, scalar, thickness, line_type, shift);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

/* reads [x, y] or {x, y}; false if v is no point */
static bool
js_poly_point(JSContext* ctx, JSValueConst v, cv::Point& p) {
  JSValue x, y;
  int32_t xi = 0, yi = 0;
  bool ok = false;

  if(!JS_IsObject(v) || js_mat_data(v))
    return false;

  if(JS_IsArray(ctx, v)) {
    x = JS_GetPropertyUint32(ctx, v, 0);
    y = JS_GetPropertyUint32(ctx, v, 1);
  } else {
    x = JS_GetPropertyStr(ctx, v, "x");
    y = JS_GetPropertyStr(ctx, v, "y");
  }

  if(JS_IsNumber(x) && JS_IsNumber(y) && !JS_ToInt32(ctx, &xi, x) && !JS_ToInt32(ctx, &yi, y)) {
    p = cv::Point(xi, yi);
    ok = true;
  }

  JS_FreeValue(ctx, x);
  JS_FreeValue(ctx, y);
  return ok;
}

/* one polygon: a CV_32SC2 Mat or an array of points */
static bool
js_poly_read(JSContext* ctx, JSValueConst v, std::vector<cv::Point>& poly) {
  JSMatData* m = js_mat_data(v);
  int64_t n;

  if(m) {
    if(m->checkVector(2, CV_32S) < 0)
      return false;

    cv::Mat flat = m->reshape(2, m->total());

    poly.assign(flat.ptr<cv::Point>(0), flat.ptr<cv::Point>(0) + flat.rows);
    return true;
  }

  if(!JS_IsArray(ctx, v) || (n = js_array_length(ctx, v)) < 0)
    return false;

  for(int64_t i = 0; i < n; i++) {
    JSValue e = JS_GetPropertyUint32(ctx, v, i);
    cv::Point p;
    bool ok = js_poly_point(ctx, e, p);

    JS_FreeValue(ctx, e);

    if(!ok)
      return false;

    poly.push_back(p);
  }

  return true;
}

/* a polygon, or an array of polygons (opencv.js passes a MatVector) */
static bool
js_poly_list(JSContext* ctx, JSValueConst v, std::vector<std::vector<cv::Point>>& polys) {
  JSValue first;
  cv::Point p;
  int64_t n;
  bool flat;

  if(js_mat_data(v)) {
    polys.resize(1);
    return js_poly_read(ctx, v, polys[0]);
  }

  if(!JS_IsArray(ctx, v) || (n = js_array_length(ctx, v)) < 0)
    return false;

  first = JS_GetPropertyUint32(ctx, v, 0);
  flat = js_poly_point(ctx, first, p);
  JS_FreeValue(ctx, first);

  if(flat) {
    polys.resize(1);
    return js_poly_read(ctx, v, polys[0]);
  }

  for(int64_t i = 0; i < n; i++) {
    JSValue e = JS_GetPropertyUint32(ctx, v, i);
    bool ok;

    polys.emplace_back();
    ok = js_poly_read(ctx, e, polys.back());
    JS_FreeValue(ctx, e);

    if(!ok)
      return false;
  }

  return true;
}

/* fillPoly(img, pts, color, lineType = LINE_8, shift = 0, offset = Point(0, 0)) */
static JSValue
js_fill_poly(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  std::vector<std::vector<cv::Point>> polys;
  std::vector<const cv::Point*> ptrs;
  std::vector<int> sizes;
  JSInputOutputArray dst;
  cv::Scalar color;
  cv::Point offset;
  int32_t line_type = cv::LINE_8, shift = 0;

  if(argc < 3)
    return JS_ThrowTypeError(ctx, "fillPoly(img, pts, color, lineType, shift, offset)");

  if(js_is_noarray((dst = js_cv_inputoutputarray(ctx, argv[0]))))
    return JS_ThrowTypeError(ctx, "argument 1 must be an image");

  if(!js_poly_list(ctx, argv[1], polys))
    return JS_ThrowTypeError(ctx, "argument 2 must be a polygon (array of points or CV_32SC2 Mat) or an array of them");

  if(!js_color_read(ctx, argv[2], &color))
    return JS_ThrowTypeError(ctx, "argument 3 must be a color");

  if(argc > 3 && JS_ToInt32(ctx, &line_type, argv[3]))
    return JS_EXCEPTION;

  if(argc > 4 && JS_ToInt32(ctx, &shift, argv[4]))
    return JS_EXCEPTION;

  if(argc > 5 && !js_poly_point(ctx, argv[5], offset))
    return JS_ThrowTypeError(ctx, "argument 6 must be a point");

  for(const auto& poly : polys) {
    ptrs.push_back(poly.data());
    sizes.push_back(poly.size());
  }

  try {
    cv::fillPoly(dst, ptrs.data(), sizes.data(), (int)polys.size(), color, line_type, shift, offset);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

/* arrowedLine(img, pt1, pt2, color, thickness?, lineType?, shift?, tipLength?) */
static JSValue
js_draw_arrowed_line(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  cv::Point pt1, pt2;
  JSColorData<double> color = {0, 0, 0};
  int32_t thickness = 1, line_type = cv::LINE_8, shift = 0;
  double tip_length = 0.1;

  if(argc < 4 || !js_point_read(ctx, argv[1], &pt1) || !js_point_read(ctx, argv[2], &pt2))
    return JS_ThrowTypeError(ctx, "arrowedLine(img, pt1, pt2, color, thickness, lineType, shift, tipLength)");

  JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[0]);

  if(js_is_noarray(dst))
    return JS_ThrowTypeError(ctx, "arrowedLine(): img must be a Mat");

  js_color_read(ctx, argv[3], &color);

  if(argc > 4)
    JS_ToInt32(ctx, &thickness, argv[4]);
  if(argc > 5)
    JS_ToInt32(ctx, &line_type, argv[5]);
  if(argc > 6)
    JS_ToInt32(ctx, &shift, argv[6]);
  if(argc > 7)
    JS_ToFloat64(ctx, &tip_length, argv[7]);

  try {
    cv::arrowedLine(dst, pt1, pt2, *reinterpret_cast<cv::Scalar const*>(&color), thickness, line_type, shift, tip_length);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

static JSValue
js_draw_polylines(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSInputOutputArray dst;
  int i = 0, ret = -1;
  JSInputOutputArray points;
  JSColorData<double> color = {0, 0, 0};
  bool is_closed = false;
  int32_t thickness = 1, line_type = cv::LINE_8, shift = 0;

  if(argc > i) {
    if(!js_is_noarray((dst = js_cv_inputoutputarray(ctx, argv[i]))))
      i++;
  } else
    dst = *dptr;

  if(argc > i)
    points = js_cv_inputoutputarray(ctx, argv[i++]);

  if(argc > i)
    is_closed = JS_ToBool(ctx, argv[i++]);

  if(argc > i)
    js_color_read(ctx, argv[i++], &color);

  if(argc > i)
    JS_ToInt32(ctx, &thickness, argv[i++]);

  if(argc > i) {
    if(JS_IsBool(argv[i]))
      line_type = JS_ToBool(ctx, argv[i++]) ? cv::LINE_AA : cv::LINE_8;
    else
      JS_ToInt32(ctx, &line_type, argv[i++]);
  }

  if(argc > i)
    JS_ToInt32(ctx, &shift, argv[i++]);

  // std::cerr << "polylines()" << " is_closed: " << is_closed << " color: " <<  (color) << " thickness: " << thickness << " line_type: " << line_type <<
  // std::endl;
  try {
    cv::polylines(dst, points, is_closed, *reinterpret_cast<cv::Scalar const*>(&color), thickness, line_type, shift);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

static JSValue
js_draw_rectangle(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSInputOutputArray dst;
  int i = 0, ret = -1;
  JSRectData<double> rect;
  JSPointData<double> points[2];
  JSColorData<uint8_t> color;
  cv::Scalar scalar;
  int32_t thickness = 1, line_type = cv::LINE_8, shift = 0;

  if(argc > i) {
    if(!js_is_noarray((dst = js_cv_inputoutputarray(ctx, argv[i]))))
      i++;
  } else
    dst = *dptr;

  if(js_is_noarray(dst))
    return JS_EXCEPTION;

  if(argc > i && js_rect_read(ctx, argv[i], &rect)) {
    i++;
  } else {
    cv::Point pt1, pt2;

    if(argc > i + 1 && js_point_read(ctx, argv[i], &pt1) && js_point_read(ctx, argv[i + 1], &pt2)) {
      rect.x = std::min(pt1.x, pt2.x);
      rect.y = std::min(pt1.y, pt2.y);
      rect.width = std::max(pt1.x, pt2.x) - rect.x;
      rect.height = std::max(pt1.y, pt2.y) - rect.y;

      i += 2;
    }
  }

  if(argc > i && js_color_read(ctx, argv[i], &color)) {
    i++;
    scalar[0] = color.arr[0];
    scalar[1] = color.arr[1];
    scalar[2] = color.arr[2];
    scalar[3] = color.arr[3];
  }

  if(argc > i)
    js_value_to(ctx, argv[i++], thickness);

  if(argc > i) {
    if(JS_IsBool(argv[i]))
      line_type = JS_ToBool(ctx, argv[i++]) ? cv::LINE_AA : cv::LINE_8;
    else
      JS_ToInt32(ctx, &line_type, argv[i++]);
  }

  if(argc > i)
    JS_ToInt32(ctx, &shift, argv[i++]);

  points[0].x = rect.x;
  points[0].y = rect.y;
  points[1].x = rect.x + rect.width;
  points[1].y = rect.y + rect.height;

  // printf("cv::rectangle %lf,%lf %lfx%lf [%.0lf,%.0lf,%.0lf,%.0lf]\n", rect.x, rect.y, rect.width, rect.height, scalar[0], scalar[1], scalar[2], scalar[3]);
  try {
    cv::rectangle(dst, points[0], points[1], scalar, thickness, line_type, shift);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

static JSValue
js_draw_keypoints(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  int i = 0, ret = -1;
  std::vector<JSKeyPointData> keypoints;
  JSColorData<double> color = {-1, -1, -1, -1};
  int32_t flags = 0; /* cv::DrawMatchesFlags::DEFAULT */
  JSInputOutputArray image = js_cv_inputoutputarray(ctx, argv[0]);
  JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[2]);

  js_array_to(ctx, argv[1], keypoints);

  if(argc > 3)
    js_color_read(ctx, argv[3], &color);

  if(argc > 4)
    JS_ToInt32(ctx, &flags, argv[4]);

  try {
    cv::drawKeypoints(image, keypoints, dst, *(cv::Scalar*)&color, cv::DrawMatchesFlags(flags));
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

static JSValue
js_put_text(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  cv::Mat* dst;
  int i = 0, ret = -1;
  JSColorData<double> color;
  JSPointData<double> point;
  std::string text, font_name;
  int32_t font_face = cv::FONT_HERSHEY_SIMPLEX, thickness = 1, line_type = cv::LINE_8;
  double font_scale = 1;
  bool bottomLeftOrigin = false;

  if(argc > i && (dst = js_mat_data2(ctx, argv[i])))
    i++;
  else
    dst = dptr;

  if(dst == nullptr)
    return JS_EXCEPTION;

  js_value_to(ctx, argv[i++], text);

  if(js_point_read(ctx, argv[i], &point)) {
    i++;
  } else {
    int32_t x, y;
    JS_ToInt32(ctx, &x, argv[i]);
    JS_ToInt32(ctx, &y, argv[i + 1]);

    point.x = x;
    point.y = y;
    i += 2;
  }

  if(i < argc) {
    if(JS_IsNumber(argv[i]))
      JS_ToInt32(ctx, &font_face, argv[i]);
    else
      js_value_to(ctx, argv[i], font_name);

#ifndef HAVE_OPENCV_FREETYPE
    if(!font_name.empty())
      return JS_ThrowInternalError(ctx, "Got a font name, but not FreeType support");
#endif

    if(++i < argc) {
      JS_ToFloat64(ctx, &font_scale, argv[i]);

      if(++i < argc) {
        js_color_read(ctx, argv[i], &color);

        if(++i < argc) {
          JS_ToInt32(ctx, &thickness, argv[i]);

          if(++i < argc) {
            JS_ToInt32(ctx, &line_type, argv[i]);

            if(++i < argc)
              bottomLeftOrigin = JS_ToBool(ctx, argv[i]);
          }
        }
      }
    }
  }

  try {
#ifdef HAVE_OPENCV_FREETYPE
#ifdef HAVE_RAW_FREETYPE2
    // See BUGS: opencv-freetype-bitmap-strike-glyphs-not-rasterized -
    // cv::freetype::FreeType2 doesn't rasterize bitmap-strike fonts
    // correctly, so those are routed through raw FreeType2 instead
    // (FreeTypeBitmapFont, include/js_freetype_bitmap.hpp). Scalable fonts
    // keep using cv::freetype::FreeType2 below, which handles them fine.
    if(!font_name.empty()) {
      ft_bitmap_font.load(font_name);

      if(ft_bitmap_font.isBitmapStrike()) {
        ft_bitmap_font.putText(*dst, text, point, (int)font_scale, cv::Scalar(color), bottomLeftOrigin);
        return JS_UNDEFINED;
      }
    }
#endif
    if(freetype2 == nullptr)
      freetype2 = cv::freetype::createFreeType2();

    if(!font_name.empty() && font_name != freetype2_face) {
      try {
        freetype2->loadFontData(font_name, 0);
      } catch(const cv::Exception& e) {
        const char *errstr = e.what(), *err2;

        if((err2 = strchr(errstr, '!')))
          errstr = err2 + 1;

        return JS_ThrowInternalError(ctx, "freetype2 exception: %s\n", errstr);
      }
      freetype2_face = font_name;
    }

    if(!font_name.empty())
      freetype2->putText(*dst, text, point, font_scale, cv::Scalar(color), thickness, line_type, bottomLeftOrigin);
    else
#endif
      cv::putText(*dst, text, point, font_face, font_scale, cv::Scalar(color), thickness < 0 ? 0 : thickness, line_type, bottomLeftOrigin);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

static JSValue
js_get_text_size(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  int i = 0, baseline = 0;
  JSSizeData<double> size;
  const char* text;
  int32_t font_face = cv::FONT_HERSHEY_SIMPLEX, thickness = 1;
  std::string font_name;
  double font_scale = 1;
  JSValue baseline_value;
  std::array<int32_t, 2> dim;

  text = JS_ToCString(ctx, argv[i++]);

  if(argc > i) {
    if(JS_IsNumber(argv[i]))
      JS_ToInt32(ctx, &font_face, argv[i]);
    else
      js_value_to(ctx, argv[i], font_name);
    i++;
  }

  if(argc > i)
    JS_ToFloat64(ctx, &font_scale, argv[i++]);

  if(argc > i)
    JS_ToInt32(ctx, &thickness, argv[i++]);

  bool handled = false;

  try {
#ifdef HAVE_OPENCV_FREETYPE
#ifdef HAVE_RAW_FREETYPE2
    // See BUGS: opencv-freetype-bitmap-strike-glyphs-not-rasterized - route
    // bitmap-strike fonts through raw FreeType2 (real per-glyph
    // bitmap_top/bitmap.rows, not a substitution) instead of
    // cv::freetype::FreeType2, matching js_put_text above.
    if(!font_name.empty()) {
      ft_bitmap_font.load(font_name);

      if(ft_bitmap_font.isBitmapStrike()) {
        size = ft_bitmap_font.getTextSize(text, (int)font_scale, &baseline);
        handled = true;
      }
    }
#endif

    if(!handled && !font_name.empty()) {
      if(freetype2 == nullptr)
        freetype2 = cv::freetype::createFreeType2();

      if(font_name != freetype2_face) {
        freetype2->loadFontData(font_name, 0);
        freetype2_face = font_name;
      }

      size = freetype2->getTextSize(text, font_scale, thickness, &baseline);

      // See BUGS (opencv-freetype-empty-bbox-garbage-metrics): upstream
      // cv::freetype::FreeType2::getTextSize() returns huge-negative garbage
      // (observed: height=-33554431, baseline=-33554432) instead of a sane
      // result whenever the string's ink bounding box is empty - harmless
      // for a lone whitespace glyph in a scalable font (the only case that
      // still reaches this branch; bitmap-strike fonts are handled above).
      // Something with zero ink draws nothing regardless of what size is
      // reported for it, so substituting the requested pixel size for
      // height and 0 for baseline is a safe default.
      if(size.height < 0 || size.height > 100000 || baseline < -100000 || baseline > 100000) {
        size.height = font_scale;
        baseline = 0;
      }

      handled = true;
    }
#endif

    if(!handled)
      size = cv::getTextSize(text, font_face, font_scale, thickness, &baseline);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  baseline_value = JS_NewInt32(ctx, baseline);

  if(js_is_function(ctx, argv[i])) {
    JS_Call(ctx, argv[i], JS_UNDEFINED, 1, const_cast<JSValueConst*>(&baseline_value));
  } else if(js_is_array(ctx, argv[i])) {
    JS_SetPropertyUint32(ctx, argv[i], 0, baseline_value);
  } else if(JS_IsObject(argv[i])) {
    JS_SetPropertyStr(ctx, argv[i], "y", baseline_value);
  }

  dim[0] = size.width;
  dim[1] = size.height;

  return js_array<int32_t>::from_sequence(ctx, dim.cbegin(), dim.cend());
}

static JSValue
js_get_font_scale_from_height(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  int32_t font_face, pixel_height, thickness = 1;
  double font_scale;

  JS_ToInt32(ctx, &font_face, argv[0]);
  JS_ToInt32(ctx, &pixel_height, argv[1]);
  if(argc > 2)
    JS_ToInt32(ctx, &thickness, argv[2]);

  try {
    font_scale = cv::getFontScaleFromHeight(font_face, pixel_height, thickness);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_NewFloat64(ctx, font_scale);
}

static JSValue
js_load_font(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  int32_t id = 0;
  std::string font_name;

  try {
#ifdef HAVE_OPENCV_FREETYPE
    if(freetype2 == nullptr)
      freetype2 = cv::freetype::createFreeType2();
#endif

    js_value_to(ctx, argv[0], font_name);
    if(argc > 1)
      js_value_to(ctx, argv[1], id);

#ifdef HAVE_OPENCV_FREETYPE
    freetype2->loadFontData(font_name, id);
#endif
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

static JSValue
js_clip_line(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSSizeData<int> img_size;
  JSRectData<int> img_rect;
  JSLineData<double>* l;
  JSPointData<double>*a, *b;
  JSLineData<int> line = {0, 0, 0, 0};
  BOOL result = FALSE;

  if((a = js_point_data(argv[1])) && (b = js_point_data(argv[2]))) {
    line.a = *a;
    line.b = *b;
  } else if((l = js_line_data(argv[1]))) {
    line.a = l->a;
    line.b = l->b;
  } else {
    return JS_ThrowTypeError(ctx, "argument 2,3: expecting Point,Point or Line");
  }

  try {
    if(js_rect_read(ctx, argv[0], &img_rect))
      result = cv::clipLine(img_rect, line.a, line.b);
    else if(js_size_read(ctx, argv[0], &img_size))
      result = cv::clipLine(img_size, line.a, line.b);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  if(a && b) {
    *a = line.a;
    *b = line.b;
  } else if(l) {
    l->a = line.a;
    l->b = line.b;
  }

  return JS_NewBool(ctx, result);
}

/* fillConvexPoly(img, pts, color, lineType = LINE_8, shift = 0): pts as for fillPoly */
static JSValue
js_fill_convex_poly(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  std::vector<cv::Point> poly;
  JSInputOutputArray img;
  cv::Scalar color;
  int32_t lineType = cv::LINE_8, shift = 0;

  if(argc < 3)
    return JS_ThrowTypeError(ctx, "fillConvexPoly(img, pts, color, lineType, shift)");

  if(js_is_noarray((img = js_cv_inputoutputarray(ctx, argv[0]))))
    return JS_ThrowTypeError(ctx, "argument 1 must be an image");

  if(!js_poly_read(ctx, argv[1], poly))
    return JS_ThrowTypeError(ctx, "argument 2 must be a polygon (array of points or CV_32SC2 Mat)");

  if(!js_color_read(ctx, argv[2], &color))
    return JS_ThrowTypeError(ctx, "argument 3 must be a color");

  if(argc > 3 && JS_ToInt32(ctx, &lineType, argv[3]))
    return JS_EXCEPTION;

  if(argc > 4 && JS_ToInt32(ctx, &shift, argv[4]))
    return JS_EXCEPTION;

  try {
    cv::fillConvexPoly(img, poly.data(), (int)poly.size(), color, lineType, shift);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

thread_local JSValue draw_proto = JS_UNDEFINED, draw_class = JS_UNDEFINED;
thread_local JSClassID js_draw_class_id = 0;

JSClassDef js_draw_class = {
    .class_name = "Draw",
    .finalizer = 0,
};

const JSCFunctionListEntry js_draw_proto_funcs[] = {
    JS_DELETE_DEF,
    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "Draw", JS_PROP_CONFIGURABLE),
};

const JSCFunctionListEntry js_draw_static_funcs[] = {
    JS_CFUNC_DEF("contour", 1, &js_draw_contour),
    JS_CFUNC_DEF("contours", 4, &js_draw_contours),
    JS_CFUNC_DEF("text", 2, &js_put_text),
    JS_CFUNC_DEF("textSize", 5, &js_get_text_size),
    JS_CFUNC_DEF("fontScaleFromHeight", 2, &js_get_font_scale_from_height),
    JS_CFUNC_DEF("loadFont", 1, &js_load_font),
    JS_CFUNC_DEF("clipLine", 3, &js_clip_line),
};

const JSCFunctionListEntry js_draw_global_funcs[] = {
    JS_CFUNC_DEF("circle", 1, &js_draw_circle),
    JS_CFUNC_DEF("ellipse", 2, &js_draw_ellipse),
    JS_CFUNC_DEF("ellipse1", 2, &js_draw_ellipse1),
    JS_CFUNC_DEF("drawContour", 1, &js_draw_contour),
    JS_CFUNC_DEF("drawContours", 4, &js_draw_contours),
    JS_CFUNC_DEF("line", 1, &js_draw_line),
    JS_CFUNC_DEF("arrowedLine", 4, &js_draw_arrowed_line),
    JS_CFUNC_DEF("fillPoly", 3, &js_fill_poly),
    JS_CFUNC_DEF("polylines", 1, &js_draw_polylines),
    JS_CFUNC_DEF("rectangle", 1, &js_draw_rectangle),
    JS_CFUNC_DEF("drawKeypoints", 3, &js_draw_keypoints),
    JS_CFUNC_DEF("putText", 2, &js_put_text),
    JS_CFUNC_DEF("getTextSize", 5, &js_get_text_size),
    JS_CFUNC_DEF("getFontScaleFromHeight", 2, &js_get_font_scale_from_height),
    JS_CFUNC_DEF("loadFont", 1, &js_load_font),
    JS_CFUNC_DEF("clipLine", 3, &js_clip_line),
    JS_CFUNC_DEF("fillConvexPoly", 3, js_fill_convex_poly),
};

int
js_draw_init(JSContext* ctx, JSModuleDef* m) {
  draw_proto = JS_NewObject(ctx);
  JS_SetPropertyFunctionList(ctx, draw_proto, js_draw_proto_funcs, countof(js_draw_proto_funcs));

  draw_class = JS_NewObjectProto(ctx, JS_NULL);

  /* set proto.constructor and ctor.prototype */
  JS_SetConstructor(ctx, draw_class, draw_proto);
  JS_SetPropertyFunctionList(ctx, draw_class, js_draw_static_funcs, countof(js_draw_static_funcs));

  JS_SetModuleExport(ctx, m, "Draw", draw_class);
  JS_SetModuleExportList(ctx, m, js_draw_global_funcs, countof(js_draw_global_funcs));

  return 0;
}

extern "C" void
js_draw_export(JSContext* ctx, JSModuleDef* m) {
  JS_AddModuleExport(ctx, m, "Draw");
  JS_AddModuleExportList(ctx, m, js_draw_global_funcs, countof(js_draw_global_funcs));
}

#if defined(JS_DRAW_MODULE)
#define JS_INIT_MODULE VISIBLE js_init_module
#else
#define JS_INIT_MODULE js_init_module_draw
#endif

JSModuleDef*
JS_INIT_MODULE(JSContext* ctx, const char* module_name) {
  JSModuleDef* m;

  if(!(m = JS_NewCModule(ctx, module_name, &js_draw_init)))
    return NULL;

  js_draw_export(ctx, m);
  return m;
}
}
