#include "js_cv.hpp"
#include "cutils.h"
#include "include/js_array.hpp"
#include "js_mat.hpp"
#include "js_point.hpp"
#include "js_umat.hpp"
#include "js_vector.hpp"
#include "include/jsbindings.hpp"
#include "algorithms/palette.hpp"
#include "include/png_write.hpp"
#include "include/png_read.hpp"
#include "include/gif_write.hpp"
#include <quickjs.h>
#include "include/util.hpp"
#include "include/js_inputoutputarray.hpp"
#include <exception>
#include <float.h>
#include <opencv2/core/cvdef.h>
#include <opencv2/core/hal/interface.h>
#include <png.h>
#include <array>
#include <cstdint>
#include <cstdio>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#ifdef HAVE_OPENCV2_XIMGPROC_HPP
#include <opencv2/ximgproc.hpp>
#endif
#include <opencv2/videoio.hpp>
#include <opencv2/calib3d.hpp>
#include <string>
#include <vector>

enum {
  HIER_NEXT = 0,
  HIER_PREV,
  HIER_CHILD,
  HIER_PARENT,
};

enum { DISPLAY_OVERLAY };

/*extern "C" {
JSValue cv_proto = JS_UNDEFINED, cv_class = JS_UNDEFINED;
thread_local JSClassID js_cv_class_id = 0;
}*/

thread_local JSValue exception_proto = JS_UNDEFINED, exception_class = JS_UNDEFINED;
thread_local JSClassID js_exception_class_id = 0;

static JSValue
js_cv_imdecode(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSInputOutputArray buf = js_cv_inputoutputarray(ctx, argv[0]);
  int32_t flags = 0;
  cv::Mat image, *dst = nullptr;

  if(argc >= 2)
    JS_ToInt32(ctx, &flags, argv[1]);

  if(argc >= 3)
    dst = js_mat_data2(ctx, argv[2]);

  image = dst ? cv::imdecode(buf, flags, dst) : cv::imdecode(buf, flags);

  return js_mat_wrap(ctx, image);
}

/*
 * imwrite / imencode write options, the optional argument after the image:
 *   [cv.IMWRITE_*, value, ...]   flat array of OpenCV params (as in C++)
 *   { palette, transparent, compression, quality, params, delay, loop }
 * a palette (array of colors) is only accepted in the object form, since
 * it cannot be told apart from a params array by its shape.
 */
struct JSWriteOptions {
  std::vector<JSColorData<uint8_t>> palette;
  std::vector<int> params, delays;
  int32_t transparent = -1, loop = 0;
  bool has_palette = false;
};

static bool
js_cv_write_options(JSContext* ctx, JSValueConst arg, const char* ext, JSWriteOptions& o) {
  JSValue v;
  int32_t n;

  if(js_is_array(ctx, arg)) {
    js_array_to(ctx, arg, o.params);
    return true;
  }
  if(!JS_IsObject(arg))
    return true;

  v = JS_GetPropertyStr(ctx, arg, "palette");
  if(!JS_IsUndefined(v)) {
    palette_read(ctx, v, o.palette);
    o.has_palette = true;
  }
  JS_FreeValue(ctx, v);

  v = JS_GetPropertyStr(ctx, arg, "transparent");
  if(!JS_IsUndefined(v) && !JS_ToInt32(ctx, &n, v))
    o.transparent = n;
  JS_FreeValue(ctx, v);

  v = JS_GetPropertyStr(ctx, arg, "loop");
  if(!JS_IsUndefined(v) && !JS_ToInt32(ctx, &n, v))
    o.loop = n;
  JS_FreeValue(ctx, v);

  v = JS_GetPropertyStr(ctx, arg, "delay");
  if(js_is_array(ctx, v))
    js_array_to(ctx, v, o.delays);
  else if(!JS_IsUndefined(v) && !JS_ToInt32(ctx, &n, v))
    o.delays.assign(1, n);
  JS_FreeValue(ctx, v);

  v = JS_GetPropertyStr(ctx, arg, "params");
  if(js_is_array(ctx, v))
    js_array_to(ctx, v, o.params);
  JS_FreeValue(ctx, v);

  // compression / quality map onto the codec's own param by extension
  v = JS_GetPropertyStr(ctx, arg, "compression");
  if(!JS_IsUndefined(v) && !JS_ToInt32(ctx, &n, v)) {
    o.params.push_back(cv::IMWRITE_PNG_COMPRESSION);
    o.params.push_back(n);
  }
  JS_FreeValue(ctx, v);

  v = JS_GetPropertyStr(ctx, arg, "quality");
  if(!JS_IsUndefined(v) && !JS_ToInt32(ctx, &n, v)) {
    o.params.push_back(str_end(ext, "webp") ? cv::IMWRITE_WEBP_QUALITY : cv::IMWRITE_JPEG_QUALITY);
    o.params.push_back(n);
  }
  JS_FreeValue(ctx, v);

  return true;
}

static void
js_cv_palette_fit(cv::InputArray image, std::vector<JSColorData<uint8_t>>& palette) {
  double max;

  cv::minMaxLoc(image, nullptr, &max);
  if(palette.size() < size_t(max))
    palette.resize(size_t(max));
}

static JSValue
js_cv_imencode(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  const char* ext = JS_ToCString(ctx, argv[0]);
  JSInputOutputArray image = js_cv_inputoutputarray(ctx, argv[1]);
  JSWriteOptions o;
  JSValue ret = JS_UNDEFINED;

  if(argc >= 3)
    js_cv_write_options(ctx, argv[2], ext, o);

  try {
    if(o.has_palette && str_end(ext, "png") && image.isMat()) {
      js_cv_palette_fit(image, o.palette);
      std::string data = png_write(image.getMatRef(), o.palette);
      ret = JS_NewArrayBufferCopy(ctx, (const uint8_t*)data.data(), data.size());
    } else {
      std::vector<uchar> buf;
      cv::imencode(ext, image, buf, o.params);
      ret = JS_NewArrayBufferCopy(ctx, buf.data(), buf.size());
    }
  } catch(const cv::Exception& e) { ret = js_cv_throw(ctx, e); }

  JS_FreeCString(ctx, ext);
  return ret;
}

static JSValue
js_cv_imread(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  const char* filename;
  size_t len;
  cv::Mat mat;
  int32_t flags = cv::IMREAD_COLOR;

  if(!(filename = JS_ToCStringLen(ctx, &len, argv[0])))
    return JS_ThrowTypeError(ctx, "argument 1 must be a filename");

  if(argc > 1)
    JS_ToInt32(ctx, &flags, argv[1]);

  try {
    // png_read() (pngpp) always returns RGBA/CV_8UC4, ignoring `flags`
    // entirely - only correct when the caller actually wants the file
    // unchanged, alpha included. Anything else (IMREAD_GRAYSCALE,
    // IMREAD_COLOR, IMREAD_ANYCOLOR, IMREAD_REDUCED_*, ...) asks for a
    // specific channel layout without alpha/palette, which only
    // cv::imread()'s own PNG codec honors.
    if(!strcasecmp(".png", (filename + len - 4)) && flags == cv::IMREAD_UNCHANGED)
      mat = png_read(filename);
    else
      mat = cv::imread(filename, flags);

    JS_FreeCString(ctx, filename);

    return js_mat_wrap(ctx, mat);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }
}

static JSValue
js_cv_imwrite(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  const char* filename = JS_ToCString(ctx, argv[0]);
  JSInputOutputArray image;
  JSWriteOptions o;
  bool ok = false;

  if(argc >= 3)
    js_cv_write_options(ctx, argv[2], filename, o);

  if(str_end(filename, "gif") && js_is_arraylike(ctx, argv[1])) {
    std::vector<cv::Mat> mats;

    js_array_to(ctx, argv[1], mats);

    if(o.delays.size() != mats.size())
      o.delays.assign(mats.size(), o.delays.empty() ? 100 : o.delays[0]);

    gif_write(filename, mats, o.delays, o.palette, o.transparent, o.loop);
    JS_FreeCString(ctx, filename);
    return JS_UNDEFINED;
  }

  image = js_cv_inputoutputarray(ctx, argv[1]);

  if(image.empty()) {
    JS_FreeCString(ctx, filename);
    return JS_ThrowInternalError(ctx, "Empty image");
  }

  try {
    if(o.has_palette && str_end(filename, ".png") && image.isMat()) {
      js_cv_palette_fit(image, o.palette);
      png_write(filename, image.getMatRef(), o.palette, o.transparent);
      ok = true;
    } else {
      ok = cv::imwrite(filename, image, o.params);
    }
  } catch(const cv::Exception& e) {
    JS_FreeCString(ctx, filename);
    return js_cv_throw(ctx, e);
  } catch(std::runtime_error& error) {
    JS_FreeCString(ctx, filename);
    return JS_ThrowInternalError(ctx, "runtime error: %s", error.what());
  }

  JS_FreeCString(ctx, filename);
  return JS_NewBool(ctx, ok);
}

static JSValue
js_cv_matfromarray(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  int32_t rows, cols, type;

  if(JS_ToInt32(ctx, &rows, argv[0]) || JS_ToInt32(ctx, &cols, argv[1]) || JS_ToInt32(ctx, &type, argv[2]))
    return JS_ThrowTypeError(ctx, "matFromArray(rows, cols, type, array): rows/cols/type must be numbers");

  cv::Mat mat(rows, cols, type);
  std::vector<double> values;
  js_array_to(ctx, argv[3], values);

  size_t total = mat.total() * size_t(mat.channels());

  if(values.size() < total)
    return JS_ThrowTypeError(ctx, "matFromArray: array has %zu elements, expected %zu", values.size(), total);

  switch(mat.depth()) {
    case CV_8U:
      for(size_t i = 0; i < total; i++)
        mat.ptr<uint8_t>()[i] = static_cast<uint8_t>(values[i]);
      break;
    case CV_8S:
      for(size_t i = 0; i < total; i++)
        mat.ptr<int8_t>()[i] = static_cast<int8_t>(values[i]);
      break;
    case CV_16U:
      for(size_t i = 0; i < total; i++)
        mat.ptr<uint16_t>()[i] = static_cast<uint16_t>(values[i]);
      break;
    case CV_16S:
      for(size_t i = 0; i < total; i++)
        mat.ptr<int16_t>()[i] = static_cast<int16_t>(values[i]);
      break;
    case CV_32S:
      for(size_t i = 0; i < total; i++)
        mat.ptr<int32_t>()[i] = static_cast<int32_t>(values[i]);
      break;
    case CV_32F:
      for(size_t i = 0; i < total; i++)
        mat.ptr<float>()[i] = static_cast<float>(values[i]);
      break;
    case CV_64F:
      for(size_t i = 0; i < total; i++)
        mat.ptr<double>()[i] = values[i];
      break;
    default: return JS_ThrowTypeError(ctx, "matFromArray: unsupported Mat depth");
  }

  return js_mat_wrap(ctx, mat);
}

/* opencv.js's cv.TermCriteria (modules/js/src/helpers.js) is a plain JS
 * constructor - `new cv.TermCriteria()` or `new cv.TermCriteria(type,
 * maxCount, epsilon)` - producing an object with named .type/.maxCount/
 * .epsilon fields, not a real embind class. qjs-opencv already treats a
 * termination criteria argument as an ad-hoc 3-element array everywhere
 * internally (js_cv.cpp's OTHER_KMEANS, js_imgproc.cpp's CamShift/
 * meanShift track handling: both js_array_to() the argument directly) -
 * so this returns a real Array with the same 3 named properties layered
 * on top, satisfying both conventions at once without touching any of
 * those existing call sites. */
static JSValue
js_cv_termcriteria_constructor(JSContext* ctx, JSValueConst new_target, int argc, JSValueConst argv[]) {
  int32_t type = 0, maxCount = 0;
  double epsilon = 0;

  if(argc > 0 && argc < 3)
    return JS_ThrowTypeError(ctx, "TermCriteria(): expected 0 or 3 arguments");

  if(argc >= 3) {
    if(JS_ToInt32(ctx, &type, argv[0]) || JS_ToInt32(ctx, &maxCount, argv[1]) || JS_ToFloat64(ctx, &epsilon, argv[2]))
      return JS_ThrowTypeError(ctx, "TermCriteria(type, maxCount, epsilon): arguments must be numbers");
  }

  JSValue arr = JS_NewArray(ctx);
  JS_SetPropertyUint32(ctx, arr, 0, JS_NewInt32(ctx, type));
  JS_SetPropertyUint32(ctx, arr, 1, JS_NewInt32(ctx, maxCount));
  JS_SetPropertyUint32(ctx, arr, 2, JS_NewFloat64(ctx, epsilon));
  JS_DefinePropertyValueStr(ctx, arr, "type", JS_NewInt32(ctx, type), JS_PROP_ENUMERABLE);
  JS_DefinePropertyValueStr(ctx, arr, "maxCount", JS_NewInt32(ctx, maxCount), JS_PROP_ENUMERABLE);
  JS_DefinePropertyValueStr(ctx, arr, "epsilon", JS_NewFloat64(ctx, epsilon), JS_PROP_ENUMERABLE);

  return arr;
}

static JSValue
js_cv_split(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  cv::Mat* src;
  std::vector<cv::Mat> dst;
  int code, dstCn = 0;
  int32_t length;

  if(argc < 1 || !(src = js_mat_data2(ctx, argv[0])))
    return JS_ThrowTypeError(ctx, "split(src, mv): src must be a Mat");

  for(int32_t i = 0; i < src->channels(); i++) {
    dst.push_back(cv::Mat(src->size(), src->type() & 0x7));
  }

  if(dst.size() >= src->channels()) {
    cv::split(*src, dst.data());

    if(JSVector<cv::Mat>* mv = argc > 1 ? JSVector<cv::Mat>::fromJS(argv[1]) : nullptr) {
      *mv->vec = dst;
      return JS_UNDEFINED;
    }

    // without an output array the channels are returned as a new array
    JSValue out = argc > 1 && JS_IsObject(argv[1]) ? JS_DupValue(ctx, argv[1]) : JS_NewArray(ctx);

    for(int32_t i = 0; i < src->channels(); i++) {
      JS_SetPropertyUint32(ctx, out, i, js_mat_wrap(ctx, dst[i]));
    }

    return argc > 1 && JS_IsObject(argv[1]) ? (JS_FreeValue(ctx, out), JS_UNDEFINED) : out;
  }

  return JS_EXCEPTION;
}

static JSValue
js_cv_normalize(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  double alpha = 1, beta = 0;
  int32_t norm_type = cv::NORM_L2, dtype = -1;

  JSInputOutputArray src = js_cv_inputoutputarray(ctx, argv[0]);
  JSInputOutputArray dst = js_cv_inputoutputarray(ctx, argv[1]);

  if(js_is_noarray(src) || js_is_noarray(dst))
    return JS_ThrowInternalError(ctx, "src or dst not an array!");

  if(argc >= 3)
    JS_ToFloat64(ctx, &alpha, argv[2]);
  if(argc >= 4)
    JS_ToFloat64(ctx, &beta, argv[3]);
  if(argc >= 5)
    JS_ToInt32(ctx, &norm_type, argv[4]);
  if(argc >= 6)
    JS_ToInt32(ctx, &dtype, argv[5]);

  JSInputArray mask = cv::noArray();

  if(argc >= 7 && JS_IsObject(argv[6]))
    mask = js_cv_inputarray(ctx, argv[6]);

  try {
    cv::normalize(src, dst, alpha, beta, norm_type, dtype, mask);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

static JSValue
js_cv_add_weighted(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSInputOutputArray dst = cv::noArray();
  double alpha, beta, gamma;
  int32_t dtype = -1;

  JSInputOutputArray a1 = js_cv_inputoutputarray(ctx, argv[0]);
  JSInputOutputArray a2 = js_cv_inputoutputarray(ctx, argv[2]);

  if(js_is_noarray(a1) || js_is_noarray(a2))
    return JS_ThrowInternalError(ctx, "a1 or a2 not an array!");

  if(argc >= 6)
    dst = js_cv_inputoutputarray(ctx, argv[5]);

  if(js_is_noarray(dst))
    return JS_ThrowInternalError(ctx, "dst not an array!");

  if(argc >= 2)
    JS_ToFloat64(ctx, &alpha, argv[1]);
  if(argc >= 4)
    JS_ToFloat64(ctx, &beta, argv[3]);
  if(argc >= 5)
    JS_ToFloat64(ctx, &gamma, argv[4]);

  if(argc >= 7)
    JS_ToInt32(ctx, &dtype, argv[6]);

  cv::addWeighted(a1, alpha, a2, beta, gamma, dst, dtype);
  return JS_UNDEFINED;
}

enum {
  MAT_COUNTNONZERO = 0,
  MAT_FINDNONZERO,
  MAT_HCONCAT,
  MAT_VCONCAT,
};

static JSValue
js_cv_mat_functions(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSValue ret = JS_UNDEFINED;
  JSInputOutputArray mat = js_cv_inputoutputarray(ctx, argv[0]);

  if(js_is_noarray(mat))
    return JS_ThrowInternalError(ctx, "mat not an array!");

  switch(magic) {
    case MAT_COUNTNONZERO: {
      ret = JS_NewInt64(ctx, cv::countNonZero(mat));
      break;
    }

    case MAT_FINDNONZERO: {
      std::vector<JSPointData<int>> output;
      cv::findNonZero(mat, output);
      ret = js_array_from(ctx, output);
      break;
    }

    case MAT_HCONCAT: {
      std::vector<cv::Mat> a;
      JSInputOutputArray dst;
      if(js_is_noarray((dst = js_cv_inputoutputarray(ctx, argv[1]))))
        return JS_ThrowInternalError(ctx, "dst not an array!");

      js_array_to(ctx, argv[0], a);
      cv::hconcat(a.data(), a.size(), dst);
      break;
    }

    case MAT_VCONCAT: {
      std::vector<cv::Mat> a;
      JSInputOutputArray dst;
      if(js_is_noarray((dst = js_cv_inputoutputarray(ctx, argv[1]))))
        return JS_ThrowInternalError(ctx, "dst not an array!");

      js_array_to(ctx, argv[0], a);
      cv::vconcat(a.data(), a.size(), dst);
      break;
    }
  }

  return ret;
}

static JSValue
js_cv_merge(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  std::vector<cv::Mat> mv;
  cv::Mat* dst;

  if(JSVector<cv::Mat>* vec = JSVector<cv::Mat>::fromJS(argv[0]))
    mv = *vec->vec;
  else if(js_array_to(ctx, argv[0], mv) == -1)
    return JS_ThrowTypeError(ctx, "merge(mv, dst): mv must be a MatVector or an array of Mat");

  dst = js_mat_data2(ctx, argv[1]);

  if(dst == nullptr)
    return JS_EXCEPTION;

  try {
    cv::merge(const_cast<const cv::Mat*>(mv.data()), mv.size(), *dst);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

static JSValue
js_cv_mix_channels(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  std::vector<cv::Mat> srcs, dsts;
  std::vector<int> fromTo;
  cv::Mat* dst;
  int i = 0;
  uint32_t n;

  if(js_array_to(ctx, argv[i++], srcs) == -1)
    return JS_EXCEPTION;

  if(i < argc && JS_IsNumber(argv[i]))
    if((n = js_value_to<uint32_t>(ctx, argv[i++])) < srcs.size())
      srcs.resize(n);

  if(js_array_to(ctx, argv[i++], dsts) == -1)
    return JS_EXCEPTION;

  if(i < argc && JS_IsNumber(argv[i]))
    if((n = js_value_to<uint32_t>(ctx, argv[i++])) < dsts.size())
      dsts.resize(n);

  if(js_array_to(ctx, argv[i++], fromTo) == -1)
    return JS_EXCEPTION;

  if(i < argc && JS_IsNumber(argv[i]))
    if((n = js_value_to<uint32_t>(ctx, argv[i++])) * 2 < fromTo.size())
      fromTo.resize(n * 2);

  cv::mixChannels(const_cast<const cv::Mat*>(srcs.data()), srcs.size(), dsts.data(), dsts.size(), fromTo.data(), fromTo.size() >> 1);

  return JS_UNDEFINED;
}

/*static JSValue
js_cv_min_max_loc(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  cv::Mat *src, *mask = nullptr;
  double minVal, maxVal;
  cv::Point minLoc, maxLoc;
  JSValue ret;

  src = js_mat_data2(ctx, argv[0]);

  if(src == nullptr)
    return JS_EXCEPTION;

  if(argc >= 2)
    if((mask = js_mat_data2(ctx, argv[1])) == nullptr)
      return JS_EXCEPTION;

  cv::minMaxLoc(*src, &minVal, &maxVal, &minLoc, &maxLoc, mask == nullptr ? cv::noArray() :
*mask);

  ret = JS_NewObject(ctx);
  JS_SetPropertyStr(ctx, ret, "minVal", JS_NewFloat64(ctx, minVal));
  JS_SetPropertyStr(ctx, ret, "maxVal", JS_NewFloat64(ctx, maxVal));
  JS_SetPropertyStr(ctx,
                    ret,
                    "minLoc",
                    js_array_from(ctx, std::array<int, 2>{minLoc.x, minLoc.y})); //
js_point_new(ctx, minLoc)); JS_SetPropertyStr(ctx, ret, "maxLoc", js_object::from_map(ctx,
                                        std::map<std::string, int>{
                                            std::pair<std::string, int>{"x", maxLoc.x},
                                            std::pair<std::string, int>{"y", maxLoc.y}})); //
js_point_new(ctx, maxLoc));

  return ret;
}*/

static JSValue
js_cv_getticks(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSValue ret = JS_UNDEFINED;
  switch(magic) {
    case 0: ret = JS_NewInt64(ctx, cv::getTickCount()); break;
    case 1: ret = JS_NewFloat64(ctx, cv::getTickFrequency()); break;
    case 2: ret = JS_NewInt64(ctx, cv::getCPUTickCount());
    default: ret = JS_EXCEPTION;
  }

  return ret;
}

static JSValue
js_cv_cpu(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSValue ret = JS_UNDEFINED;

  switch(magic) {
    case 0: ret = JS_NewInt32(ctx, cv::getNumberOfCPUs()); break;
    case 1: ret = JS_NewString(ctx, cv::getCPUFeaturesLine().c_str()); break;
    default: ret = JS_EXCEPTION;
  }

  return ret;
}

enum {
  BITWISE_AND = 0,
  BITWISE_OR,
  BITWISE_XOR,
  BITWISE_NOT,
};

static JSValue
js_cv_bitwise(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSInputOutputArray src = js_cv_inputoutputarray(ctx, argv[0]);
  JSInputOutputArray other = cv::noArray(), dst = src;
  int i = 1;

  if(magic != BITWISE_NOT)
    if(i < argc)
      other = js_cv_inputoutputarray(ctx, argv[i++]);

  if(i < argc)
    dst = js_cv_inputoutputarray(ctx, argv[i++]);

  JSInputArray mask = cv::noArray();
  if(i < argc)
    mask = js_cv_inputarray(ctx, argv[i++]);

  std::string s_str, o_str, d_str;

  s_str = dump(src);
  o_str = dump(other);
  d_str = dump(dst);

  // printf("js_cv_bitwise %s src=%s other=%s dst=%s\n", ((const char*[]){"cv::bitwise_and", "cv::bitwise_or", "cv::bitwise_xor", "cv::bitwise_not"})[magic],
  // s_str.c_str(), o_str.c_str(), d_str.c_str());

  switch(magic) {
    case BITWISE_AND: cv::bitwise_and(src, other, dst, mask); break;
    case BITWISE_OR: cv::bitwise_or(src, other, dst, mask); break;
    case BITWISE_XOR: cv::bitwise_xor(src, other, dst, mask); break;
    case BITWISE_NOT: cv::bitwise_not(src, dst, mask); break;
    default: return JS_EXCEPTION;
  }

  return JS_UNDEFINED;
}

enum {
  MATH_ABSDIFF = 0,
  MATH_ADD,
  MATH_COMPARE,
  MATH_DIVIDE,
  MATH_GEMM,
  MATH_MAX,
  MATH_MIN,
  MATH_MULTIPLY,
  MATH_SOLVE,
  MATH_SUBTRACT,
};

/*
 * Operand of a two-operand math function: a plain number becomes
 * cv::Scalar::all(n) (every channel, like numpy broadcasting), a plain
 * array a cv::Scalar/vector, anything else resolves as before. The Scalar
 * lives in js_inputarray_slot() because cv::_InputArray only points at it.
 */
static JSInputArray
js_cv_math_operand(JSContext* ctx, JSValueConst value) {
  if(JS_IsNumber(value)) {
    double d;

    if(!JS_ToFloat64(ctx, &d, value)) {
      JSInputArraySlot& slot = js_inputarray_slot();

      slot.scalar = cv::Scalar::all(d);
      return JSInputArray(slot.scalar);
    }
  } else if(js_is_array(ctx, value))
    return js_cv_inputarray(ctx, value);

  return js_cv_inputoutputarray(ctx, value);
}

static JSValue
js_cv_math(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSValue ret = JS_UNDEFINED;
  JSInputArray src1 = argc >= 1 ? js_cv_math_operand(ctx, argv[0]) : JSInputArray(cv::noArray());
  JSInputArray src2 = argc >= 2 ? js_cv_math_operand(ctx, argv[1]) : JSInputArray(cv::noArray());
  JSOutputArray dst = argc >= 3 ? js_cv_inputoutputarray(ctx, argv[2]) : cv::noArray();

  switch(magic) {
    case MATH_ABSDIFF: {
      cv::absdiff(src1, src2, dst);
      break;
    }

    case MATH_ADD: {
      JSInputArray mask;
      int32_t dtype = -1;

      if(argc >= 4)
        mask = js_cv_inputarray(ctx, argv[3]);

      if(argc >= 5)
        JS_ToInt32(ctx, &dtype, argv[4]);

      cv::add(src1, src2, dst, mask, dtype);
      break;
    }

    case MATH_COMPARE: {
      int32_t cmpop = 0;

      if(argc >= 4)
        JS_ToInt32(ctx, &cmpop, argv[3]);

      cv::compare(src1, src2, dst, cmpop);
      break;
    }

    case MATH_DIVIDE: {
      double scale = 1;
      int dtype = -1;
      if(argc >= 4)
        JS_ToFloat64(ctx, &scale, argv[3]);
      if(argc >= 5)
        JS_ToInt32(ctx, &dtype, argv[4]);

      cv::divide(src1, src2, dst, scale, dtype);
      break;
    }

    case MATH_MAX: {
      cv::max(src1, src2, dst);
      break;
    }

    case MATH_MIN: {
      cv::min(src1, src2, dst);
      break;
    }

    case MATH_MULTIPLY: {
      double scale = 1;
      int dtype = -1;
      if(argc >= 4)
        JS_ToFloat64(ctx, &scale, argv[3]);
      if(argc >= 5)
        JS_ToInt32(ctx, &dtype, argv[4]);
      cv::multiply(src1, src2, dst, scale, dtype);
      break;
    }

    case MATH_SOLVE: {
      int flags = cv::DECOMP_LU;
      if(argc >= 4)
        JS_ToInt32(ctx, &flags, argv[3]);
      cv::solve(src1, src2, dst, flags);
      break;
    }

    case MATH_SUBTRACT: {
      JSInputArray mask;
      int32_t dtype = -1;
      if(argc >= 4)
        mask = js_cv_inputarray(ctx, argv[3]);
      if(argc >= 5)
        JS_ToInt32(ctx, &dtype, argv[4]);
      cv::subtract(src1, src2, dst, mask, dtype);
      break;
    }
  }

  return ret;
}

enum {
  CORE_CONVERTFP16 = 0,
  CORE_CONVERTSCALEABS,
  CORE_COPYMAKEBORDER,
  CORE_COPYTO,
  CORE_DCT,
  CORE_DFT,
  CORE_EXP,
  CORE_EXTRACTCHANNEL,
  CORE_FLIP,
  CORE_IDCT,
  CORE_IDFT,
  CORE_INVERT,
  CORE_LOG,
  CORE_MULTRANSPOSED,
  CORE_PERSPECTIVETRANSFORM,
  CORE_REDUCE,
  CORE_ROTATE,
  CORE_SORT,
  CORE_SORTIDX,
  CORE_SQRT,
  CORE_TRANSFORM,
  CORE_TRANSPOSE,
  CORE_DEPTH_TO_STRING,
};

static JSValue
js_cv_core(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSInputArray src;
  JSValue ret = JS_UNDEFINED;

  if(argc >= 1)
    src = js_cv_inputarray(ctx, argv[0]);

  JSOutputArray dst = argc >= 2 ? js_cv_inputoutputarray(ctx, argv[1]) : cv::noArray();

  switch(magic) {
#ifdef HAVE_OPENCV_CONVERT_FP16
    case CORE_CONVERTFP16: {
      cv::convertFp16(src, dst);
      break;
    }
#endif

    case CORE_CONVERTSCALEABS: {
      double alpha = 1, beta = 0;
      if(argc >= 3)
        JS_ToFloat64(ctx, &alpha, argv[2]);
      if(argc >= 4)
        JS_ToFloat64(ctx, &beta, argv[3]);
      cv::convertScaleAbs(src, dst, alpha, beta);
      break;
    }

    case CORE_COPYMAKEBORDER: {
      int32_t top, bottom, left, right, borderType;
      cv::Scalar value = cv::Scalar();
      if(argc >= 3)
        JS_ToInt32(ctx, &top, argv[2]);
      if(argc >= 4)
        JS_ToInt32(ctx, &bottom, argv[3]);
      if(argc >= 5)
        JS_ToInt32(ctx, &left, argv[4]);
      if(argc >= 6)
        JS_ToInt32(ctx, &right, argv[5]);
      if(argc >= 7)
        JS_ToInt32(ctx, &borderType, argv[6]);
      if(argc >= 8)
        js_color_read(ctx, argv[7], &value);

      cv::copyMakeBorder(src, dst, top, bottom, left, right, borderType, value);

      break;
    }

    case CORE_COPYTO: {
      JSInputArray mask = cv::noArray();
      if(argc >= 3)
        mask = js_cv_inputarray(ctx, argv[2]);
      cv::copyTo(src, dst, mask);
      break;
    }

    case CORE_DCT: {
      int32_t flags = 0;
      if(argc >= 3)
        JS_ToInt32(ctx, &flags, argv[2]);
      cv::dct(src, dst, flags);
      break;
    }

    case CORE_DFT: {
      int32_t flags = 0, nonZeroRows = 0;
      if(argc >= 3)
        JS_ToInt32(ctx, &flags, argv[2]);
      if(argc >= 4)
        JS_ToInt32(ctx, &nonZeroRows, argv[3]);
      cv::dft(src, dst, flags, nonZeroRows);
      break;
    }

    case CORE_EXP: {
      cv::exp(src, dst);
      break;
    }

    case CORE_EXTRACTCHANNEL: {
      int32_t coi = 0;
      if(argc >= 3)
        JS_ToInt32(ctx, &coi, argv[2]);
      cv::extractChannel(src, dst, coi);
      break;
    }

    case CORE_FLIP: {
      int32_t flipCode = 0;
      if(argc >= 3)
        JS_ToInt32(ctx, &flipCode, argv[2]);
      cv::flip(src, dst, flipCode);
      break;
    }

    case CORE_IDCT: {
      int32_t flags = 0;
      if(argc >= 3)
        JS_ToInt32(ctx, &flags, argv[2]);
      cv::idct(src, dst, flags);
      break;
    }

    case CORE_IDFT: {
      int32_t flags = 0, nonZeroRows = 0;
      if(argc >= 3)
        JS_ToInt32(ctx, &flags, argv[2]);
      if(argc >= 4)
        JS_ToInt32(ctx, &nonZeroRows, argv[3]);
      cv::idft(src, dst, flags, nonZeroRows);
      break;
    }

    case CORE_INVERT: {
      int flags = cv::DECOMP_LU;
      if(argc >= 3)
        JS_ToInt32(ctx, &flags, argv[2]);
      cv::invert(src, dst, flags);
      break;
    }

    case CORE_LOG: {
      cv::log(src, dst);
      break;
    }

    case CORE_MULTRANSPOSED: {
      BOOL aTa;
      JSInputArray delta = cv::noArray();
      double scale = 1;
      int32_t dtype = -1;

      if(argc >= 3)
        aTa = JS_ToBool(ctx, argv[2]);
      if(argc >= 4)
        delta = js_cv_inputarray(ctx, argv[3]);
      if(argc >= 5)
        JS_ToFloat64(ctx, &scale, argv[4]);
      if(argc >= 6)
        JS_ToInt32(ctx, &dtype, argv[5]);
      cv::mulTransposed(src, dst, aTa, delta, scale, dtype);

      break;
    }

    case CORE_PERSPECTIVETRANSFORM: {
      JSInputArray m = cv::noArray();

      if(argc > 2)
        m = js_cv_inputarray(ctx, argv[2]);

      cv::perspectiveTransform(src, dst, m);
      break;
    }

    case CORE_REDUCE: {
      int32_t dim, rtype, dtype = -1;
      if(argc >= 3)
        JS_ToInt32(ctx, &dim, argv[2]);
      if(argc >= 4)
        JS_ToInt32(ctx, &rtype, argv[3]);
      if(argc >= 5)
        JS_ToInt32(ctx, &dtype, argv[4]);
      cv::reduce(src, dst, dim, rtype, dtype);
      break;
    }

    case CORE_ROTATE: {
      int32_t rotateCode = 0;
      if(argc >= 3)
        JS_ToInt32(ctx, &rotateCode, argv[2]);
      cv::rotate(src, dst, rotateCode);
      break;
    }

    case CORE_SORT: {
      int32_t flags;
      if(argc >= 3)
        JS_ToInt32(ctx, &flags, argv[2]);
      cv::sort(src, dst, flags);
      break;
    }

    case CORE_SORTIDX: {
      int32_t flags;
      if(argc >= 3)
        JS_ToInt32(ctx, &flags, argv[2]);
      cv::sortIdx(src, dst, flags);
      break;
      break;
    }

    case CORE_SQRT: {
      cv::sqrt(src, dst);
      break;
    }

    case CORE_TRANSFORM: {
      JSInputArray m = cv::noArray();
      if(argc >= 3)
        m = js_cv_inputarray(ctx, argv[2]);

      cv::transform(src, dst, m);
      break;
    }

    case CORE_TRANSPOSE: {
      cv::transpose(src, dst);
      break;
    }

    case CORE_DEPTH_TO_STRING: {
      int32_t depth = -1;
      const char* s;
      JSMatData* m;

      if(JS_IsObject(argv[0]) && (m = js_mat_data(argv[0])))
        depth = m->depth();
      else
        JS_ToInt32(ctx, &depth, argv[0]);

      if((s = cv::depthToString(depth)))
        ret = JS_NewString(ctx, s);
      else
        ret = JS_NULL;

      break;
    }
  }

  return ret;
}

enum {
  OTHER_TRANSPOSE_ND = 0,
  OTHER_CALC_COVAR_MATRIX,
  OTHER_CART_TO_POLAR,
  OTHER_DETERMINANT,
  OTHER_EIGEN,
  OTHER_EIGEN_NON_SYMMETRIC,
  OTHER_GEMM,
  OTHER_GET_OPTIMAL_DFT_SIZE,
  OTHER_CHECK_RANGE,
  OTHER_IN_RANGE,
  OTHER_INSERT_CHANNEL,
  OTHER_LUT,
  OTHER_MAGNITUDE,
  OTHER_MAHALANOBIS,
  OTHER_MEAN,
  OTHER_MEAN_STD_DEV,
  OTHER_MIN_MAX_IDX,
  OTHER_MIN_MAX_LOC,
  OTHER_MUL_SPECTRUMS,
  OTHER_NORM,
  OTHER_PATCH_NANS,
  OTHER_PHASE,
  OTHER_POLAR_TO_CART,
  OTHER_POW,
  OTHER_RANDN,
  OTHER_RAND_SHUFFLE,
  OTHER_RANDU,
  OTHER_REPEAT,
  OTHER_SCALE_ADD,
  OTHER_SET_IDENTITY,
  OTHER_SOLVE_CUBIC,
  OTHER_SOLVE_POLY,
  OTHER_SUM,
  OTHER_TRACE,
  OTHER_RGB,
  OTHER_SWAP,
  OTHER_SCALAR,
  OTHER_SCALAR_ALL,
  OTHER_HSV2RGB,
  OTHER_RGB2HSV,
  OTHER_COLORCONVERT,
  OTHER_FORMAT,
  OTHER_CVROUND,
  OTHER_CVCEIL,
  OTHER_CVFLOOR,
  OTHER_KMEANS,
};

static JSValue
js_cv_vector(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  int n = magic >> 8;
  TypedArrayType type(TypedArrayValue(magic & 0xffff));
  std::vector<JSValue> args;

  if(argc > n)
    argc = n;

  for(int i = 0; i < argc; i++)
    args.push_back(argv[i]);

  for(int i = argc; i < n; i++)
    args.push_back(JS_UNDEFINED);

  JSValue ctor = js_typedarray_ctor(ctx, type);
  JSValue of = JS_GetPropertyStr(ctx, ctor, "of");
  JSValue ret = JS_Call(ctx, of, ctor, args.size(), args.data());

  JS_FreeValue(ctx, of);
  JS_FreeValue(ctx, ctor);
  return ret;
}

static JSValue
js_cv_other(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSValue ret = JS_UNDEFINED;
  JSInputOutputArray src = argc >= 1 ? js_cv_inputoutputarray(ctx, argv[0]) : cv::noArray();

  try {
    switch(magic) {
      case OTHER_TRANSPOSE_ND: {
        JSOutputArray dst = js_cv_outputarray(ctx, argv[2]);
        std::vector<int> order;

        js_value_to(ctx, argv[1], order);

        cv::transposeND(src, order, dst);
        break;
      }

      case OTHER_MEAN: {
        cv::Scalar mean;
        JSInputArray mask = cv::noArray();
        if(argc >= 2)
          mask = js_cv_inputarray(ctx, argv[1]);
        mean = cv::mean(src, mask);
        ret = js_color_new(ctx, mean);
        break;
      }

      case OTHER_CALC_COVAR_MATRIX: {
        JSOutputArray covar = cv::noArray();
        JSInputOutputArray mean = cv::noArray();
        int32_t flags, ctype = CV_64F;

        if(argc >= 2)
          covar = js_cv_outputarray(ctx, argv[1]);
        if(argc >= 3)
          mean = js_cv_inputoutputarray(ctx, argv[2]);
        if(argc >= 4)
          JS_ToInt32(ctx, &flags, argv[3]);
        if(argc >= 5)
          JS_ToInt32(ctx, &ctype, argv[4]);
        cv::calcCovarMatrix(src, covar, mean, flags, ctype);
        break;
      }

      case OTHER_CART_TO_POLAR: {
        JSInputArray y = cv::noArray();
        JSOutputArray magnitude = cv::noArray(), angle = cv::noArray();
        BOOL angleInDegrees = FALSE;

        if(argc >= 2)
          y = js_cv_inputarray(ctx, argv[1]);
        if(argc >= 3)
          magnitude = js_cv_outputarray(ctx, argv[2]);
        if(argc >= 4)
          angle = js_cv_outputarray(ctx, argv[3]);
        if(argc >= 5)
          angleInDegrees = JS_ToBool(ctx, argv[4]);
        cv::cartToPolar(src, y, magnitude, angle, angleInDegrees);
        break;
      }

      case OTHER_DETERMINANT: {
        double d;
        d = cv::determinant(src);
        ret = JS_NewFloat64(ctx, d);
        break;
      }

      case OTHER_EIGEN: {
        JSOutputArray eigenvalues = cv::noArray(), eigenvectors = cv::noArray();
        if(argc >= 2)
          eigenvalues = js_cv_outputarray(ctx, argv[1]);
        if(argc >= 3)
          eigenvectors = js_cv_outputarray(ctx, argv[2]);
        ret = JS_NewBool(ctx, cv::eigen(src, eigenvalues, eigenvectors));
        break;
      }

      case OTHER_EIGEN_NON_SYMMETRIC: {
        JSOutputArray eigenvalues = cv::noArray(), eigenvectors = cv::noArray();
        if(argc >= 2)
          eigenvalues = js_cv_outputarray(ctx, argv[1]);
        if(argc >= 3)
          eigenvectors = js_cv_outputarray(ctx, argv[2]);
        cv::eigenNonSymmetric(src, eigenvalues, eigenvectors);

        break;
      }

      /* Real matrix multiplication (opencv.js has no Mat.matMul() - this is
       * the free function opencv.js itself exposes for it, per
       * core_array.d.ts: gemm(src1, src2, alpha, src3, beta, dst, flags?).
       * cv.Mat.mul() is a different, elementwise operation - see BUGS:
       * mat-mul-is-elementwise-not-matrix-multiplication. */
      case OTHER_GEMM: {
        JSInputArray src2 = cv::noArray(), src3 = cv::noArray();
        JSOutputArray dst = cv::noArray();
        double alpha = 1, beta = 0;
        int32_t flags = 0;

        if(argc >= 2)
          src2 = js_cv_inputarray(ctx, argv[1]);
        if(argc >= 3)
          JS_ToFloat64(ctx, &alpha, argv[2]);
        if(argc >= 4)
          src3 = js_cv_inputarray(ctx, argv[3]);
        if(argc >= 5)
          JS_ToFloat64(ctx, &beta, argv[4]);
        if(argc >= 6)
          dst = js_cv_outputarray(ctx, argv[5]);
        if(argc >= 7)
          JS_ToInt32(ctx, &flags, argv[6]);

        cv::gemm(src, src2, alpha, src3, beta, dst, flags);
        break;
      }

      /* The padding-size helper real DFT code always calls first - see
       * BUGS: opencvjs-getoptimaldftsize-missing. Takes/returns a plain
       * int, not an InputArray - `src` above is unused here, same as
       * OTHER_CVROUND/OTHER_CVFLOOR/OTHER_CVCEIL. */
      case OTHER_GET_OPTIMAL_DFT_SIZE: {
        ret = JS_NewInt32(ctx, cv::getOptimalDFTSize(js_value_to<int32_t>(ctx, argv[0])));
        break;
      }

      case OTHER_CHECK_RANGE: {
        BOOL result, quiet = TRUE;
        JSPointData<int> position, *pos = 0;
        double minVal = -DBL_MAX, maxVal = DBL_MAX;
        if(argc >= 2)
          quiet = JS_ToBool(ctx, argv[1]);
        if(argc >= 3) {
          js_point_read(ctx, argv[2], &position);
          pos = &position;
        }
        if(argc >= 4)
          JS_ToFloat64(ctx, &minVal, argv[3]);
        if(argc >= 5)
          JS_ToFloat64(ctx, &maxVal, argv[4]);
        result = cv::checkRange(src, quiet, pos, minVal, maxVal);
        ret = JS_NewBool(ctx, result);
        break;
      }

      case OTHER_IN_RANGE: {
        JSInputArray lowerb = cv::Scalar(0, 0, 0, 0), upperb = cv::Scalar(0, 0, 0, 0);
        JSOutputArray dst = cv::noArray();

        if(argc >= 2)
          lowerb = js_cv_inputarray(ctx, argv[1]);
        if(argc >= 3)
          upperb = js_cv_inputarray(ctx, argv[2]);
        if(argc >= 4)
          dst = js_cv_outputarray(ctx, argv[3]);

        cv::inRange(src, lowerb, upperb, dst);
        break;
      }

      case OTHER_INSERT_CHANNEL: {
        JSInputOutputArray dst = cv::noArray();
        int32_t coi;
        if(argc >= 2)
          dst = js_cv_inputoutputarray(ctx, argv[1]);
        if(argc >= 3)
          JS_ToInt32(ctx, &coi, argv[2]);
        cv::insertChannel(src, dst, coi);
        break;
      }

      case OTHER_LUT: {
        JSInputArray lut = cv::noArray();
        JSOutputArray dst = cv::noArray();
        if(argc >= 2)
          lut = js_cv_inputarray(ctx, argv[1]);
        if(argc >= 3)
          dst = js_cv_outputarray(ctx, argv[2]);
        cv::LUT(src, lut, dst);
        break;
      }

      case OTHER_KMEANS: {
        JSInputOutputArray bestLabels = cv::noArray();
        JSOutputArray centers = cv::noArray();
        int32_t k = 0, attempts = 1, flags = cv::KMEANS_RANDOM_CENTERS;
        std::vector<double> crit;
        cv::TermCriteria criteria(cv::TermCriteria::COUNT + cv::TermCriteria::EPS, 10, 1.0);

        JS_ToInt32(ctx, &k, argv[1]);

        if(argc >= 3)
          bestLabels = js_cv_inputoutputarray(ctx, argv[2]);
        if(argc >= 4) {
          js_array_to(ctx, argv[3], crit);

          if(crit.size() >= 3)
            criteria = cv::TermCriteria(int(crit[0]), int(crit[1]), crit[2]);
        }
        if(argc >= 5)
          JS_ToInt32(ctx, &attempts, argv[4]);
        if(argc >= 6)
          JS_ToInt32(ctx, &flags, argv[5]);
        if(argc >= 7)
          centers = js_cv_outputarray(ctx, argv[6]);

        ret = JS_NewFloat64(ctx, cv::kmeans(src, k, bestLabels, criteria, attempts, flags, centers));
        break;
      }

      case OTHER_MAGNITUDE: {
        JSInputArray y = cv::noArray();
        JSOutputArray magnitude = cv::noArray();
        if(argc >= 2)
          y = js_cv_inputarray(ctx, argv[1]);
        if(argc >= 3)
          magnitude = js_cv_outputarray(ctx, argv[2]);
        cv::magnitude(src, y, magnitude);
        break;
      }

      case OTHER_MAHALANOBIS: {
        JSInputArray v2 = cv::noArray(), icovar = cv::noArray();
        if(argc >= 2)
          v2 = js_cv_inputarray(ctx, argv[1]);
        if(argc >= 3)
          icovar = js_cv_inputarray(ctx, argv[2]);
        ret = JS_NewFloat64(ctx, cv::Mahalanobis(src, v2, icovar));
        break;
      }

      case OTHER_MEAN_STD_DEV: {
        JSOutputArray mean = cv::noArray(), stdDev = cv::noArray();
        JSInputArray mask = cv::noArray();
        if(argc >= 2)
          mean = js_cv_outputarray(ctx, argv[1]);
        if(argc >= 3)
          stdDev = js_cv_outputarray(ctx, argv[2]);
        if(argc >= 4)
          mask = js_cv_inputarray(ctx, argv[3]);
        cv::meanStdDev(src, mean, stdDev, mask);

        break;
      }

      case OTHER_MIN_MAX_IDX: {
        JSInputArray mask = cv::noArray();
        double minVal, maxVal;
        std::vector<int> minIdx(src.dims()), maxIdx(src.dims());

        JSValueConst results[4];
        // std::array<JSValue, 4> results;

        if(argc >= 6)
          mask = js_cv_inputarray(ctx, argv[5]);

        cv::minMaxIdx(src, &minVal, &maxVal, minIdx.data(), maxIdx.data(), mask);

        results[0] = js_value_from(ctx, minVal);
        results[1] = js_value_from(ctx, maxVal);
        results[2] = js_value_from(ctx, minIdx);
        results[3] = js_value_from(ctx, maxIdx);

        for(size_t i = 0; i < 4; i++)
          if(argc > int(i) + 1 && js_is_function(ctx, argv[i + 1]))
            JS_Call(ctx, argv[i + 1], JS_NULL, 1, results + i);

        ret = js_array<JSValue>::from_sequence(ctx, const_cast<JSValue*>(&results[0]), const_cast<JSValue*>(&results[4]));
        break;
      }

      case OTHER_MIN_MAX_LOC: {
        JSInputArray mask = cv::noArray();
        double minVal, maxVal;
        JSPointData<int> minLoc, maxLoc;
        std::array<JSValueConst, 4> results;

        if(argc >= 6)
          mask = js_cv_inputarray(ctx, argv[5]);

        cv::minMaxLoc(src, &minVal, &maxVal, &minLoc, &maxLoc, mask);

        results[0] = JS_NewFloat64(ctx, minVal);
        results[1] = JS_NewFloat64(ctx, maxVal);
        results[2] = js_point_new(ctx, minLoc);
        results[3] = js_point_new(ctx, maxLoc);

        for(size_t i = 0; i < 4; i++)
          if(argc > int(i) + 1 && js_is_function(ctx, argv[i + 1]))
            JS_Call(ctx, argv[i + 1], JS_NULL, 1, &results[i]);

        ret = js_array<JSValue>::from_sequence(ctx, const_cast<JSValue*>(results.data()), const_cast<JSValue*>(results.data() + 4));

        /* opencv.js returns {minVal, maxVal, minLoc, maxLoc}; attach the
         * same fields by name on top of the positional array so both
         * calling conventions work. */
        JS_SetPropertyStr(ctx, ret, "minVal", JS_DupValue(ctx, results[0]));
        JS_SetPropertyStr(ctx, ret, "maxVal", JS_DupValue(ctx, results[1]));
        JS_SetPropertyStr(ctx, ret, "minLoc", JS_DupValue(ctx, results[2]));
        JS_SetPropertyStr(ctx, ret, "maxLoc", JS_DupValue(ctx, results[3]));
        break;
      }

      case OTHER_MUL_SPECTRUMS: {
        JSInputArray b = cv::noArray();
        JSOutputArray c = cv::noArray();
        int32_t flags = 0;
        BOOL conjB = FALSE;

        if(argc >= 2)
          b = js_cv_inputarray(ctx, argv[1]);
        if(argc >= 3)
          c = js_cv_outputarray(ctx, argv[2]);
        if(argc >= 4)
          JS_ToInt32(ctx, &flags, argv[3]);
        if(argc >= 5)
          conjB = JS_ToBool(ctx, argv[4]);
        cv::mulSpectrums(src, b, c, flags, conjB);
        break;
      }

      case OTHER_NORM: {
        int32_t normType = cv::NORM_L2;
        JSInputArray src2 = cv::noArray(), mask = cv::noArray();
        int i = 1;
        bool two_mats = false;

        if(argc > i && JS_IsObject(argv[i])) {
          src2 = js_cv_inputarray(ctx, argv[i++]);
          two_mats = true;
        }

        if(argc > i && JS_IsNumber(argv[i])) {
          JS_ToInt32(ctx, &normType, argv[i++]);
        }

        if(argc > i && JS_IsObject(argv[i]))
          mask = js_cv_inputarray(ctx, argv[i++]);

        if(two_mats)
          ret = JS_NewFloat64(ctx, cv::norm(src, src2, normType, mask));
        else
          ret = JS_NewFloat64(ctx, cv::norm(src, normType, mask));

        break;
      }

      case OTHER_PATCH_NANS: {
        double val = 0;

        if(argc >= 2)
          JS_ToFloat64(ctx, &val, argv[1]);
        cv::patchNaNs(src, val);
        break;
      }

      case OTHER_PHASE: {
        JSInputArray y = cv::noArray();
        JSOutputArray angle = cv::noArray();
        BOOL angleInDegrees = FALSE;

        if(argc >= 2)
          y = js_cv_inputarray(ctx, argv[1]);
        if(argc >= 3)
          angle = js_cv_outputarray(ctx, argv[2]);
        if(argc >= 4)
          angleInDegrees = JS_ToBool(ctx, argv[3]);
        cv::phase(src, y, angle, angleInDegrees);
        break;
      }

      case OTHER_POLAR_TO_CART: {
        JSInputArray angle = cv::noArray();
        JSOutputArray x = cv::noArray(), y = cv::noArray();
        BOOL angleInDegrees = FALSE;

        if(argc >= 2)
          angle = js_cv_inputarray(ctx, argv[1]);
        if(argc >= 3)
          x = js_cv_outputarray(ctx, argv[2]);
        if(argc >= 4)
          y = js_cv_outputarray(ctx, argv[3]);
        if(argc >= 5)
          angleInDegrees = JS_ToBool(ctx, argv[4]);
        cv::polarToCart(src, angle, x, y, angleInDegrees);
        break;
      }

      case OTHER_POW: {
        double power;
        JSOutputArray dst = cv::noArray();

        if(argc >= 2)
          JS_ToFloat64(ctx, &power, argv[1]);
        if(argc >= 3)
          dst = js_cv_outputarray(ctx, argv[2]);
        cv::pow(src, power, dst);
        break;
      }

      case OTHER_RANDN: {
        JSInputArray mean = cv::noArray(), stddev = cv::noArray();
        if(argc >= 2)
          mean = js_cv_inputarray(ctx, argv[1]);
        if(argc >= 3)
          stddev = js_cv_inputarray(ctx, argv[2]);
        cv::randn(src, mean, stddev);
        break;
      }

      case OTHER_RAND_SHUFFLE: {
        double iterFactor = 1;
        if(argc >= 2)
          JS_ToFloat64(ctx, &iterFactor, argv[1]);

        cv::randShuffle(src, iterFactor);
        break;
      }

      case OTHER_RANDU: {
        JSInputArray low = cv::noArray(), high = cv::noArray();
        if(argc >= 2)
          low = js_cv_inputarray(ctx, argv[1]);
        if(argc >= 3)
          high = js_cv_inputarray(ctx, argv[2]);
        cv::randu(src, low, high);
        break;
      }

      case OTHER_REPEAT: {
        int32_t nx, ny;
        JSOutputArray dst = cv::noArray();

        if(argc >= 2)
          JS_ToInt32(ctx, &nx, argv[1]);
        if(argc >= 3)
          JS_ToInt32(ctx, &ny, argv[2]);
        if(argc >= 4)
          dst = js_cv_outputarray(ctx, argv[3]);
        cv::repeat(src, nx, ny, dst);
        break;
      }

      case OTHER_SCALE_ADD: {
        double alpha;
        JSInputArray src2 = cv::noArray();
        JSOutputArray dst = cv::noArray();

        if(argc >= 2)
          JS_ToFloat64(ctx, &alpha, argv[1]);
        if(argc >= 3)
          src2 = js_cv_inputarray(ctx, argv[2]);

        if(argc >= 4)
          dst = js_cv_outputarray(ctx, argv[3]);

        cv::scaleAdd(src, alpha, src2, dst);
        break;
      }

      case OTHER_SET_IDENTITY: {
        cv::Scalar s = cv::Scalar(1);

        if(argc >= 2)
          js_color_read(ctx, argv[1], &s);

        cv::setIdentity(src, s);
        break;
      }

      case OTHER_SOLVE_CUBIC: {
        JSOutputArray dst = cv::noArray();
        if(argc >= 2)
          dst = js_cv_outputarray(ctx, argv[1]);
        ret = JS_NewInt32(ctx, cv::solveCubic(src, dst));
        break;
      }

      case OTHER_SOLVE_POLY: {
        JSOutputArray dst = cv::noArray();
        int32_t maxIters = 300;

        if(argc >= 2)
          dst = js_cv_outputarray(ctx, argv[1]);
        if(argc >= 3)
          JS_ToInt32(ctx, &maxIters, argv[2]);
        ret = JS_NewFloat64(ctx, cv::solvePoly(src, dst, maxIters));
        break;
      }

      case OTHER_SUM: {
        cv::Scalar r = cv::sum(src);
        ret = js_color_new(ctx, r);
        break;
      }

      case OTHER_TRACE: {
        cv::Scalar r = cv::trace(src);
        ret = js_color_new(ctx, r);
        break;
      }

      case OTHER_RGB: {
        cv::Scalar color;
        JS_ToFloat64(ctx, &color[2], argv[0]);
        JS_ToFloat64(ctx, &color[1], argv[1]);
        JS_ToFloat64(ctx, &color[0], argv[2]);
        ret = js_color_new(ctx, color);
        break;
      }

      case OTHER_SWAP: {
        cv::UMat *um1, *um2;
        cv::Mat *m1, *m2;

        if((um1 = js_umat_data(argv[0]))) {
          if(!(um2 = js_umat_data(argv[1]))) {
            ret = JS_ThrowInternalError(ctx, "argument 2 must be a cv.UMat");
          } else {
            cv::swap(*um1, *um2);
          }
        } else if((m1 = js_mat_data(argv[0]))) {
          if(!(m2 = js_mat_data(argv[1]))) {
            ret = JS_ThrowInternalError(ctx, "argument 2 must be a cv.Mat");
          } else {
            cv::swap(*m1, *m2);
          }
        } else {
          ret = JS_ThrowInternalError(ctx, "argument 1 must be a Mat or UMat");
        }

        break;
      }

      case OTHER_SCALAR: {
        cv::Scalar v;

        if(argc >= 1 && JS_IsObject(argv[0])) {
          uint32_t index = 0;

          if(argc > 1)
            js_number_read(ctx, argv[1], &index);

          std::vector<double> vec = js_is_iterable(ctx, argv[0]) ? JSConverter<std::vector<double>>::fromJS(ctx, argv[0]) : std::vector<double>();

          if(uint64_t(index) + 4 <= vec.size())
            for(int i = 0; i < 4; ++i)
              v[i] = vec[index + i];
          else
            js_scalar_read(ctx, argv[0], v);
        } else
          for(int i = 0; i < 4 && i < argc; ++i)
            js_number_read(ctx, argv[i], &v[i]);

        ret = js_typedarray_from(ctx, *reinterpret_cast<std::array<double, 4>*>(&v));
        break;
      }

      case OTHER_SCALAR_ALL: {
        double v = 0;
        if(argc >= 1)
          js_number_read(ctx, argv[0], &v);

        cv::Scalar s(v, v, v, v);
        ret = js_typedarray_from(ctx, *reinterpret_cast<std::array<double, 4>*>(&s));
        break;
      }

      case OTHER_HSV2RGB: {
        cv::Scalar v = {0, 0, 0, 255};

        if(argc > 1 || js_scalar_read(ctx, argv[0], v) < 3)
          for(int i = 0; i < 4 && i < argc; ++i)
            js_number_read(ctx, argv[i], &v[i]);

        double a = v[3];

        v = hsv_to_rgb(v);
        v[3] = a;

        ret = js_value_from(ctx, v);
        break;
      }

      case OTHER_RGB2HSV: {
        cv::Scalar v = {0, 0, 0, 255};

        if(argc > 1 || js_scalar_read(ctx, argv[0], v) < 3)
          for(int i = 0; i < 4 && i < argc; ++i)
            js_number_read(ctx, argv[i], &v[i]);

        double a = v[3];
        v = rgb_to_hsv(v);
        v[3] = a;

        ret = js_value_from(ctx, v);
        break;
      }

      case OTHER_COLORCONVERT: {
        cv::Scalar v = {0, 0, 0, 255};
        int32_t flag = 0, i = 0;

        js_value_to(ctx, argv[i++], flag);

        if(i < argc && js_scalar_read(ctx, argv[i], v) >= 3) {
        } else
          for(; i < 4 && i < argc; ++i)
            js_number_read(ctx, argv[i], &v[i]);

        double a = v[3];
        v = color_convert(v, flag);
        v[3] = a;

        ret = js_value_from(ctx, v);
        break;
      }

        /*case OTHER_FORMAT: {
          const char* fmt;

          if((fmt = JS_ToCString(ctx, argv[0]))) {
            const char* x = fmt;

            while(*x) {

              if(*x == '%') {
              again:
                switch(*++x) {
                  case '%': break;
                  case 'l':
                  case 'z':
                  case 'j': goto again;

                  case 's': {
                    break;
                  }
                  case 'c': {
                    break;
                  }
                  case 'f': break;
                  case 'g': break;

                  case 's': {
                    break;
                  }
                }
              }

              ++x;
            }
          }

          break;
        }*/

      case OTHER_CVROUND: {
        ret = JS_NewFloat64(ctx, cvRound(js_value_to<double>(ctx, argv[0])));
        break;
      }

      case OTHER_CVFLOOR: {
        ret = JS_NewFloat64(ctx, cvFloor(js_value_to<double>(ctx, argv[0])));
        break;
      }

      case OTHER_CVCEIL: {
        ret = JS_NewFloat64(ctx, cvCeil(js_value_to<double>(ctx, argv[0])));
        break;
      }
    }
  } catch(const cv::Exception& e) { ret = js_cv_throw(ctx, e); }

  return ret;
}

void
js_cv_finalizer(JSRuntime* rt, JSValue val) {
}

JSClassDef js_cv_class = {
    .class_name = "cv",
    .finalizer = js_cv_finalizer,
};

enum {
  SAMPLES_FINDFILE,
  SAMPLES_FINDFILEORKEEP,
  SAMPLES_ADDSAMPLESDATASEARCHPATH,
  SAMPLES_ADDSAMPLESDATASEARCHSUBDIRECTORY,
};

static JSValue
js_cv_samples_function(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSValue ret = JS_UNDEFINED;

  switch(magic) {
    case SAMPLES_FINDFILE: {
      const char* relative_path = JS_ToCString(ctx, argv[0]);
      BOOL required = FALSE, silentMode = FALSE;

      if(argc > 1)
        required = JS_ToBool(ctx, argv[1]);
      if(argc > 2)
        silentMode = JS_ToBool(ctx, argv[2]);

      ret = JS_NewString(ctx, cv::samples::findFile(relative_path, required, silentMode).c_str());

      JS_FreeCString(ctx, relative_path);
      break;
    }

    case SAMPLES_FINDFILEORKEEP: {
      const char* relative_path = JS_ToCString(ctx, argv[0]);
      BOOL silentMode = FALSE;

      if(argc > 1)
        silentMode = JS_ToBool(ctx, argv[1]);

      ret = JS_NewString(ctx, cv::samples::findFileOrKeep(relative_path, silentMode).c_str());

      JS_FreeCString(ctx, relative_path);
      break;
    }

    case SAMPLES_ADDSAMPLESDATASEARCHPATH: {
      const char* path = JS_ToCString(ctx, argv[0]);

      cv::samples::addSamplesDataSearchPath(path);

      JS_FreeCString(ctx, path);
      break;
    }

    case SAMPLES_ADDSAMPLESDATASEARCHSUBDIRECTORY: {
      const char* path = JS_ToCString(ctx, argv[0]);

      cv::samples::addSamplesDataSearchSubDirectory(path);

      JS_FreeCString(ctx, path);
      break;
    }
  }

  return ret;
}

js_function_list_t js_cv_samples_funcs{
    JS_CFUNC_MAGIC_DEF("findFile", 1, js_cv_samples_function, SAMPLES_FINDFILE),
    JS_CFUNC_MAGIC_DEF("findFileOrKeep", 1, js_cv_samples_function, SAMPLES_FINDFILEORKEEP),
    JS_CFUNC_MAGIC_DEF("addSamplesDataSearchPath", 1, js_cv_samples_function, SAMPLES_ADDSAMPLESDATASEARCHPATH),
    JS_CFUNC_MAGIC_DEF("addSamplesDataSearchSubDirectory", 1, js_cv_samples_function, SAMPLES_ADDSAMPLESDATASEARCHSUBDIRECTORY),
};

js_function_list_t js_cv_static_funcs{
    JS_CFUNC_DEF("imdecode", 1, js_cv_imdecode),
    JS_CFUNC_DEF("imencode", 1, js_cv_imencode),
    JS_CFUNC_DEF("imread", 1, js_cv_imread),
    JS_CFUNC_DEF("imwrite", 2, js_cv_imwrite),
    JS_CFUNC_DEF("matFromArray", 4, js_cv_matfromarray),
    JS_CFUNC_SPECIAL_DEF("TermCriteria", 3, constructor, js_cv_termcriteria_constructor),
    JS_CFUNC_DEF("split", 2, js_cv_split),
    JS_CFUNC_DEF("normalize", 2, js_cv_normalize),
    JS_CFUNC_DEF("merge", 2, js_cv_merge),
    JS_CFUNC_DEF("mixChannels", 3, js_cv_mix_channels),
    JS_CFUNC_DEF("addWeighted", 6, js_cv_add_weighted),
    JS_CFUNC_MAGIC_DEF("getTickCount", 0, js_cv_getticks, 0),
    JS_CFUNC_MAGIC_DEF("getTickFrequency", 0, js_cv_getticks, 1),
    JS_CFUNC_MAGIC_DEF("getCPUTickCount", 0, js_cv_getticks, 2),
    JS_CFUNC_MAGIC_DEF("getNumberOfCPUs", 0, js_cv_cpu, 0),
    JS_CFUNC_MAGIC_DEF("getCPUFeaturesLine", 0, js_cv_cpu, 1),
    JS_CFUNC_MAGIC_DEF("bitwise_and", 3, js_cv_bitwise, BITWISE_AND),
    JS_CFUNC_MAGIC_DEF("bitwise_or", 3, js_cv_bitwise, BITWISE_OR),
    JS_CFUNC_MAGIC_DEF("bitwise_xor", 3, js_cv_bitwise, BITWISE_XOR),
    JS_CFUNC_MAGIC_DEF("bitwise_not", 2, js_cv_bitwise, BITWISE_NOT),
    JS_CFUNC_MAGIC_DEF("countNonZero", 1, js_cv_mat_functions, MAT_COUNTNONZERO),
    JS_CFUNC_MAGIC_DEF("findNonZero", 1, js_cv_mat_functions, MAT_FINDNONZERO),
    JS_CFUNC_MAGIC_DEF("hconcat", 2, js_cv_mat_functions, MAT_HCONCAT),
    JS_CFUNC_MAGIC_DEF("vconcat", 2, js_cv_mat_functions, MAT_VCONCAT),

    JS_PROP_STRING_DEF("CV_VERSION_STATUS", CV_VERSION_STATUS, 0),
    JS_PROP_DOUBLE_DEF("CV_PI", CV_PI, 0),
    JS_PROP_DOUBLE_DEF("CV_2PI", CV_2PI, 0),
    JS_PROP_DOUBLE_DEF("CV_LOG2", CV_LOG2, 0),

    JS_CFUNC_MAGIC_DEF("absdiff", 3, js_cv_math, MATH_ABSDIFF),
    JS_CFUNC_MAGIC_DEF("add", 3, js_cv_math, MATH_ADD),
    JS_CFUNC_MAGIC_DEF("compare", 3, js_cv_math, MATH_COMPARE),
    JS_CFUNC_MAGIC_DEF("divide", 3, js_cv_math, MATH_DIVIDE),
    JS_CFUNC_MAGIC_DEF("max", 3, js_cv_math, MATH_MAX),
    JS_CFUNC_MAGIC_DEF("min", 3, js_cv_math, MATH_MIN),
    JS_CFUNC_MAGIC_DEF("multiply", 3, js_cv_math, MATH_MULTIPLY),
    JS_CFUNC_MAGIC_DEF("solve", 3, js_cv_math, MATH_SOLVE),
    JS_CFUNC_MAGIC_DEF("subtract", 3, js_cv_math, MATH_SUBTRACT),

#ifdef HAVE_OPENCV_CONVERT_FP16
    JS_CFUNC_MAGIC_DEF("convertFp16", 2, js_cv_core, CORE_CONVERTFP16),
#endif
    JS_CFUNC_MAGIC_DEF("convertScaleAbs", 2, js_cv_core, CORE_CONVERTSCALEABS),
    JS_CFUNC_MAGIC_DEF("copyMakeBorder", 7, js_cv_core, CORE_COPYMAKEBORDER),
    JS_CFUNC_MAGIC_DEF("copyTo", 2, js_cv_core, CORE_COPYTO),
    JS_CFUNC_MAGIC_DEF("dct", 2, js_cv_core, CORE_DCT),
    JS_CFUNC_MAGIC_DEF("dft", 2, js_cv_core, CORE_DFT),
    JS_CFUNC_MAGIC_DEF("exp", 2, js_cv_core, CORE_EXP),
    JS_CFUNC_MAGIC_DEF("extractChannel", 3, js_cv_core, CORE_EXTRACTCHANNEL),
    JS_CFUNC_MAGIC_DEF("flip", 3, js_cv_core, CORE_FLIP),
    JS_CFUNC_MAGIC_DEF("idct", 2, js_cv_core, CORE_IDCT),
    JS_CFUNC_MAGIC_DEF("idft", 2, js_cv_core, CORE_IDFT),
    JS_CFUNC_MAGIC_DEF("invert", 2, js_cv_core, CORE_INVERT),
    JS_CFUNC_MAGIC_DEF("log", 2, js_cv_core, CORE_LOG),
    JS_CFUNC_MAGIC_DEF("mulTransposed", 3, js_cv_core, CORE_MULTRANSPOSED),
    JS_CFUNC_MAGIC_DEF("perspectiveTransform", 2, js_cv_core, CORE_PERSPECTIVETRANSFORM),
    JS_CFUNC_MAGIC_DEF("reduce", 4, js_cv_core, CORE_REDUCE),
    JS_CFUNC_MAGIC_DEF("rotate", 3, js_cv_core, CORE_ROTATE),
    JS_CFUNC_MAGIC_DEF("sort", 3, js_cv_core, CORE_SORT),
    JS_CFUNC_MAGIC_DEF("sortIdx", 3, js_cv_core, CORE_SORTIDX),
    JS_CFUNC_MAGIC_DEF("sqrt", 2, js_cv_core, CORE_SQRT),
    JS_CFUNC_MAGIC_DEF("transform", 3, js_cv_core, CORE_TRANSFORM),
    JS_CFUNC_MAGIC_DEF("transpose", 2, js_cv_core, CORE_TRANSPOSE),
    JS_CFUNC_MAGIC_DEF("depthToString", 1, js_cv_core, CORE_DEPTH_TO_STRING),

    JS_CFUNC_MAGIC_DEF("transposeND", 3, js_cv_other, OTHER_TRANSPOSE_ND),
    JS_CFUNC_MAGIC_DEF("calcCovarMatrix", 4, js_cv_other, OTHER_CALC_COVAR_MATRIX),
    JS_CFUNC_MAGIC_DEF("cartToPolar", 4, js_cv_other, OTHER_CART_TO_POLAR),
    JS_CFUNC_MAGIC_DEF("checkRange", 1, js_cv_other, OTHER_CHECK_RANGE),
    JS_CFUNC_MAGIC_DEF("determinant", 1, js_cv_other, OTHER_DETERMINANT),
    JS_CFUNC_MAGIC_DEF("eigen", 2, js_cv_other, OTHER_EIGEN),
    JS_CFUNC_MAGIC_DEF("eigenNonSymmetric", 3, js_cv_other, OTHER_EIGEN_NON_SYMMETRIC),
    JS_CFUNC_MAGIC_DEF("gemm", 7, js_cv_other, OTHER_GEMM),
    JS_CFUNC_MAGIC_DEF("getOptimalDFTSize", 1, js_cv_other, OTHER_GET_OPTIMAL_DFT_SIZE),
    JS_CFUNC_MAGIC_DEF("inRange", 4, js_cv_other, OTHER_IN_RANGE),
    JS_CFUNC_MAGIC_DEF("insertChannel", 3, js_cv_other, OTHER_INSERT_CHANNEL),
    JS_CFUNC_MAGIC_DEF("kmeans", 3, js_cv_other, OTHER_KMEANS),
    JS_CFUNC_MAGIC_DEF("LUT", 3, js_cv_other, OTHER_LUT),
    JS_CFUNC_MAGIC_DEF("magnitude", 3, js_cv_other, OTHER_MAGNITUDE),
    JS_CFUNC_MAGIC_DEF("Mahalanobis", 3, js_cv_other, OTHER_MAHALANOBIS),
    JS_CFUNC_MAGIC_DEF("mean", 1, js_cv_other, OTHER_MEAN),
    JS_CFUNC_MAGIC_DEF("meanStdDev", 3, js_cv_other, OTHER_MEAN_STD_DEV),
    JS_CFUNC_MAGIC_DEF("minMaxIdx", 2, js_cv_other, OTHER_MIN_MAX_IDX),
    JS_CFUNC_MAGIC_DEF("minMaxLoc", 2, js_cv_other, OTHER_MIN_MAX_LOC),
    JS_CFUNC_MAGIC_DEF("mulSpectrums", 4, js_cv_other, OTHER_MUL_SPECTRUMS),
    JS_CFUNC_MAGIC_DEF("norm", 2, js_cv_other, OTHER_NORM),
    JS_CFUNC_MAGIC_DEF("patchNaNs", 1, js_cv_other, OTHER_PATCH_NANS),
    JS_CFUNC_MAGIC_DEF("phase", 3, js_cv_other, OTHER_PHASE),
    JS_CFUNC_MAGIC_DEF("polarToCart", 4, js_cv_other, OTHER_POLAR_TO_CART),
    JS_CFUNC_MAGIC_DEF("pow", 3, js_cv_other, OTHER_POW),
    JS_CFUNC_MAGIC_DEF("randn", 3, js_cv_other, OTHER_RANDN),
    JS_CFUNC_MAGIC_DEF("randShuffle", 1, js_cv_other, OTHER_RAND_SHUFFLE),
    JS_CFUNC_MAGIC_DEF("randu", 3, js_cv_other, OTHER_RANDU),
    JS_CFUNC_MAGIC_DEF("repeat", 4, js_cv_other, OTHER_REPEAT),
    JS_CFUNC_MAGIC_DEF("scaleAdd", 4, js_cv_other, OTHER_SCALE_ADD),
    JS_CFUNC_MAGIC_DEF("setIdentity", 1, js_cv_other, OTHER_SET_IDENTITY),
    JS_CFUNC_MAGIC_DEF("solveCubic", 2, js_cv_other, OTHER_SOLVE_CUBIC),
    JS_CFUNC_MAGIC_DEF("solvePoly", 2, js_cv_other, OTHER_SOLVE_POLY),
    JS_CFUNC_MAGIC_DEF("sum", 1, js_cv_other, OTHER_SUM),
    JS_CFUNC_MAGIC_DEF("trace", 1, js_cv_other, OTHER_TRACE),
    JS_CFUNC_MAGIC_DEF("CV_RGB", 3, js_cv_other, OTHER_RGB),
    JS_CFUNC_MAGIC_DEF("swap", 2, js_cv_other, OTHER_SWAP),
    JS_CFUNC_MAGIC_DEF("HSVtoRGB", 1, js_cv_other, OTHER_HSV2RGB),
    JS_CFUNC_MAGIC_DEF("RGBtoHSV", 1, js_cv_other, OTHER_RGB2HSV),
    JS_CFUNC_MAGIC_DEF("colorConvert", 2, js_cv_other, OTHER_COLORCONVERT),
    // JS_CFUNC_MAGIC_DEF("format", 1, js_cv_other, OTHER_FORMAT),
    // Scalar constructor and Scalar.all are created manually in js_cv_init
    JS_CFUNC_MAGIC_DEF("cvRound", 1, js_cv_other, OTHER_CVROUND),
    JS_CFUNC_MAGIC_DEF("cvFloor", 1, js_cv_other, OTHER_CVFLOOR),
    JS_CFUNC_MAGIC_DEF("cvCeil", 1, js_cv_other, OTHER_CVCEIL),

    JS_OBJECT_DEF("samples", js_cv_samples_funcs.data(), int(js_cv_samples_funcs.size()), JS_PROP_C_W_E),

};

#define VEC_TYPE(n, type) (((n) << 8) | (type))

js_function_list_t js_cv_constructors{
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec2b", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(2, TYPEDARRAY_BITS_8 | TYPEDARRAY_UNSIGNED)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec3b", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(3, TYPEDARRAY_BITS_8 | TYPEDARRAY_UNSIGNED)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec4b", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(4, TYPEDARRAY_BITS_8 | TYPEDARRAY_UNSIGNED)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec2s", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(2, TYPEDARRAY_BITS_16 | TYPEDARRAY_SIGNED)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec3s", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(3, TYPEDARRAY_BITS_16 | TYPEDARRAY_SIGNED)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec4s", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(4, TYPEDARRAY_BITS_16 | TYPEDARRAY_SIGNED)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec2w", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(2, TYPEDARRAY_BITS_16 | TYPEDARRAY_UNSIGNED)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec3w", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(3, TYPEDARRAY_BITS_16 | TYPEDARRAY_UNSIGNED)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec4w", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(4, TYPEDARRAY_BITS_16 | TYPEDARRAY_UNSIGNED)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec2i", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(2, TYPEDARRAY_BITS_32 | TYPEDARRAY_SIGNED)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec3i", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(3, TYPEDARRAY_BITS_32 | TYPEDARRAY_SIGNED)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec4i", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(4, TYPEDARRAY_BITS_32 | TYPEDARRAY_SIGNED)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec6i", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(6, TYPEDARRAY_BITS_32 | TYPEDARRAY_SIGNED)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec8i", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(8, TYPEDARRAY_BITS_32 | TYPEDARRAY_SIGNED)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec2f", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(2, TYPEDARRAY_BITS_32 | TYPEDARRAY_FLOATING_POINT)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec3f", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(3, TYPEDARRAY_BITS_32 | TYPEDARRAY_FLOATING_POINT)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec4f", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(4, TYPEDARRAY_BITS_32 | TYPEDARRAY_FLOATING_POINT)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec6f", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(6, TYPEDARRAY_BITS_32 | TYPEDARRAY_FLOATING_POINT)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec2d", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(2, TYPEDARRAY_BITS_64 | TYPEDARRAY_FLOATING_POINT)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec3d", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(3, TYPEDARRAY_BITS_64 | TYPEDARRAY_FLOATING_POINT)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec4d", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(4, TYPEDARRAY_BITS_64 | TYPEDARRAY_FLOATING_POINT)),
    JS_CFUNC_SPECIAL_MAGIC_DEF("Vec6d", 0, constructor_or_func_magic, js_cv_vector, VEC_TYPE(6, TYPEDARRAY_BITS_64 | TYPEDARRAY_FLOATING_POINT)),
};

js_function_list_t js_cv_constants{
    JS_CONSTANT(CV_VERSION_MAJOR),
    JS_CONSTANT(CV_VERSION_MINOR),
    JS_CONSTANT(CV_VERSION_REVISION),
    JS_CV_CONSTANT(CMP_EQ),
    JS_CV_CONSTANT(CMP_GT),
    JS_CV_CONSTANT(CMP_GE),
    JS_CV_CONSTANT(CMP_LT),
    JS_CV_CONSTANT(CMP_LE),
    JS_CV_CONSTANT(CMP_NE),
    JS_CONSTANT(CV_8U),
    JS_CONSTANT(CV_8S),
    JS_CONSTANT(CV_16U),
    JS_CONSTANT(CV_16S),
    JS_CONSTANT(CV_32S),
    JS_CONSTANT(CV_32F),
    JS_CONSTANT(CV_64F),
    JS_CONSTANT(CV_8UC1),
    JS_CONSTANT(CV_8UC2),
    JS_CONSTANT(CV_8UC3),
    JS_CONSTANT(CV_8UC4),
    JS_CONSTANT(CV_8SC1),
    JS_CONSTANT(CV_8SC2),
    JS_CONSTANT(CV_8SC3),
    JS_CONSTANT(CV_8SC4),
    JS_CONSTANT(CV_16UC1),
    JS_CONSTANT(CV_16UC2),
    JS_CONSTANT(CV_16UC3),
    JS_CONSTANT(CV_16UC4),
    JS_CONSTANT(CV_16SC1),
    JS_CONSTANT(CV_16SC2),
    JS_CONSTANT(CV_16SC3),
    JS_CONSTANT(CV_16SC4),
    JS_CONSTANT(CV_32SC1),
    JS_CONSTANT(CV_32SC2),
    JS_CONSTANT(CV_32SC3),
    JS_CONSTANT(CV_32SC4),
    JS_CONSTANT(CV_32FC1),
    JS_CONSTANT(CV_32FC2),
    JS_CONSTANT(CV_32FC3),
    JS_CONSTANT(CV_32FC4),
    JS_CONSTANT(CV_64FC1),
    JS_CONSTANT(CV_64FC2),
    JS_CONSTANT(CV_64FC3),
    JS_CONSTANT(CV_64FC4),
#if CV_VERSION_MAJOR >= 5
    /* New depths in OpenCV 5.0 - see include/util.hpp's mattype_* helpers
     * and js_typed_array.hpp's TypedArrayType::cv_type() for the matching
     * BigInt64Array/BigUint64Array <-> CV_64S/CV_64U plumbing. */
    JS_CONSTANT(CV_16BF),
    JS_CONSTANT(CV_Bool),
    JS_CONSTANT(CV_64U),
    JS_CONSTANT(CV_64S),
    JS_CONSTANT(CV_32U),
    JS_CONSTANT(CV_16BFC1),
    JS_CONSTANT(CV_16BFC2),
    JS_CONSTANT(CV_16BFC3),
    JS_CONSTANT(CV_16BFC4),
    JS_CONSTANT(CV_BoolC1),
    JS_CONSTANT(CV_BoolC2),
    JS_CONSTANT(CV_BoolC3),
    JS_CONSTANT(CV_BoolC4),
    JS_CONSTANT(CV_64UC1),
    JS_CONSTANT(CV_64UC2),
    JS_CONSTANT(CV_64UC3),
    JS_CONSTANT(CV_64UC4),
    JS_CONSTANT(CV_64SC1),
    JS_CONSTANT(CV_64SC2),
    JS_CONSTANT(CV_64SC3),
    JS_CONSTANT(CV_64SC4),
    JS_CONSTANT(CV_32UC1),
    JS_CONSTANT(CV_32UC2),
    JS_CONSTANT(CV_32UC3),
    JS_CONSTANT(CV_32UC4),
#endif
    JS_CV_CONSTANT(NORM_HAMMING),
    JS_CV_CONSTANT(NORM_HAMMING2),
    JS_CV_CONSTANT(NORM_INF),
    JS_CV_CONSTANT(NORM_L1),
    JS_CV_CONSTANT(NORM_L2),
    JS_CV_CONSTANT(NORM_L2SQR),
    JS_CV_CONSTANT(NORM_MINMAX),
    JS_CV_CONSTANT(NORM_RELATIVE),
    JS_CV_CONSTANT(NORM_TYPE_MASK),
    JS_CV_CONSTANT(COLOR_BGR2BGRA),
    JS_CV_CONSTANT(COLOR_RGB2RGBA),
    JS_CV_CONSTANT(COLOR_BGRA2BGR),
    JS_CV_CONSTANT(COLOR_RGBA2RGB),
    JS_CV_CONSTANT(COLOR_BGR2RGBA),
    JS_CV_CONSTANT(COLOR_RGB2BGRA),
    JS_CV_CONSTANT(COLOR_RGBA2BGR),
    JS_CV_CONSTANT(COLOR_BGRA2RGB),
    JS_CV_CONSTANT(COLOR_BGR2RGB),
    JS_CV_CONSTANT(COLOR_RGB2BGR),
    JS_CV_CONSTANT(COLOR_BGRA2RGBA),
    JS_CV_CONSTANT(COLOR_RGBA2BGRA),
    JS_CV_CONSTANT(COLOR_BGR2GRAY),
    JS_CV_CONSTANT(COLOR_RGB2GRAY),
    JS_CV_CONSTANT(COLOR_GRAY2BGR),
    JS_CV_CONSTANT(COLOR_GRAY2RGB),
    JS_CV_CONSTANT(COLOR_GRAY2BGRA),
    JS_CV_CONSTANT(COLOR_GRAY2RGBA),
    JS_CV_CONSTANT(COLOR_BGRA2GRAY),
    JS_CV_CONSTANT(COLOR_RGBA2GRAY),
    JS_CV_CONSTANT(COLOR_BGR2BGR565),
    JS_CV_CONSTANT(COLOR_RGB2BGR565),
    JS_CV_CONSTANT(COLOR_BGR5652BGR),
    JS_CV_CONSTANT(COLOR_BGR5652RGB),
    JS_CV_CONSTANT(COLOR_BGRA2BGR565),
    JS_CV_CONSTANT(COLOR_RGBA2BGR565),
    JS_CV_CONSTANT(COLOR_BGR5652BGRA),
    JS_CV_CONSTANT(COLOR_BGR5652RGBA),
    JS_CV_CONSTANT(COLOR_GRAY2BGR565),
    JS_CV_CONSTANT(COLOR_BGR5652GRAY),
    JS_CV_CONSTANT(COLOR_BGR2BGR555),
    JS_CV_CONSTANT(COLOR_RGB2BGR555),
    JS_CV_CONSTANT(COLOR_BGR5552BGR),
    JS_CV_CONSTANT(COLOR_BGR5552RGB),
    JS_CV_CONSTANT(COLOR_BGRA2BGR555),
    JS_CV_CONSTANT(COLOR_RGBA2BGR555),
    JS_CV_CONSTANT(COLOR_BGR5552BGRA),
    JS_CV_CONSTANT(COLOR_BGR5552RGBA),
    JS_CV_CONSTANT(COLOR_GRAY2BGR555),
    JS_CV_CONSTANT(COLOR_BGR5552GRAY),
    JS_CV_CONSTANT(COLOR_BGR2XYZ),
    JS_CV_CONSTANT(COLOR_RGB2XYZ),
    JS_CV_CONSTANT(COLOR_XYZ2BGR),
    JS_CV_CONSTANT(COLOR_XYZ2RGB),
    JS_CV_CONSTANT(COLOR_BGR2YCrCb),
    JS_CV_CONSTANT(COLOR_RGB2YCrCb),
    JS_CV_CONSTANT(COLOR_YCrCb2BGR),
    JS_CV_CONSTANT(COLOR_YCrCb2RGB),
    JS_CV_CONSTANT(COLOR_BGR2HSV),
    JS_CV_CONSTANT(COLOR_RGB2HSV),
    JS_CV_CONSTANT(COLOR_BGR2Lab),
    JS_CV_CONSTANT(COLOR_RGB2Lab),
    JS_CV_CONSTANT(COLOR_BGR2Luv),
    JS_CV_CONSTANT(COLOR_RGB2Luv),
    JS_CV_CONSTANT(COLOR_BGR2HLS),
    JS_CV_CONSTANT(COLOR_RGB2HLS),
    JS_CV_CONSTANT(COLOR_HSV2BGR),
    JS_CV_CONSTANT(COLOR_HSV2RGB),
    JS_CV_CONSTANT(COLOR_Lab2BGR),
    JS_CV_CONSTANT(COLOR_Lab2RGB),
    JS_CV_CONSTANT(COLOR_Luv2BGR),
    JS_CV_CONSTANT(COLOR_Luv2RGB),
    JS_CV_CONSTANT(COLOR_HLS2BGR),
    JS_CV_CONSTANT(COLOR_HLS2RGB),
    JS_CV_CONSTANT(COLOR_BGR2HSV_FULL),
    JS_CV_CONSTANT(COLOR_RGB2HSV_FULL),
    JS_CV_CONSTANT(COLOR_BGR2HLS_FULL),
    JS_CV_CONSTANT(COLOR_RGB2HLS_FULL),
    JS_CV_CONSTANT(COLOR_HSV2BGR_FULL),
    JS_CV_CONSTANT(COLOR_HSV2RGB_FULL),
    JS_CV_CONSTANT(COLOR_HLS2BGR_FULL),
    JS_CV_CONSTANT(COLOR_HLS2RGB_FULL),
    JS_CV_CONSTANT(COLOR_LBGR2Lab),
    JS_CV_CONSTANT(COLOR_LRGB2Lab),
    JS_CV_CONSTANT(COLOR_LBGR2Luv),
    JS_CV_CONSTANT(COLOR_LRGB2Luv),
    JS_CV_CONSTANT(COLOR_Lab2LBGR),
    JS_CV_CONSTANT(COLOR_Lab2LRGB),
    JS_CV_CONSTANT(COLOR_Luv2LBGR),
    JS_CV_CONSTANT(COLOR_Luv2LRGB),
    JS_CV_CONSTANT(COLOR_BGR2YUV),
    JS_CV_CONSTANT(COLOR_RGB2YUV),
    JS_CV_CONSTANT(COLOR_YUV2BGR),
    JS_CV_CONSTANT(COLOR_YUV2RGB),
    JS_CV_CONSTANT(COLOR_YUV2RGB_NV12),
    JS_CV_CONSTANT(COLOR_YUV2BGR_NV12),
    JS_CV_CONSTANT(COLOR_YUV2RGB_NV21),
    JS_CV_CONSTANT(COLOR_YUV2BGR_NV21),
    JS_CV_CONSTANT(COLOR_YUV420sp2RGB),
    JS_CV_CONSTANT(COLOR_YUV420sp2BGR),
    JS_CV_CONSTANT(COLOR_YUV2RGBA_NV12),
    JS_CV_CONSTANT(COLOR_YUV2BGRA_NV12),
    JS_CV_CONSTANT(COLOR_YUV2RGBA_NV21),
    JS_CV_CONSTANT(COLOR_YUV2BGRA_NV21),
    JS_CV_CONSTANT(COLOR_YUV420sp2RGBA),
    JS_CV_CONSTANT(COLOR_YUV420sp2BGRA),
    JS_CV_CONSTANT(COLOR_YUV2RGB_YV12),
    JS_CV_CONSTANT(COLOR_YUV2BGR_YV12),
    JS_CV_CONSTANT(COLOR_YUV2RGB_IYUV),
    JS_CV_CONSTANT(COLOR_YUV2BGR_IYUV),
    JS_CV_CONSTANT(COLOR_YUV2RGB_I420),
    JS_CV_CONSTANT(COLOR_YUV2BGR_I420),
    JS_CV_CONSTANT(COLOR_YUV420p2RGB),
    JS_CV_CONSTANT(COLOR_YUV420p2BGR),
    JS_CV_CONSTANT(COLOR_YUV2RGBA_YV12),
    JS_CV_CONSTANT(COLOR_YUV2BGRA_YV12),
    JS_CV_CONSTANT(COLOR_YUV2RGBA_IYUV),
    JS_CV_CONSTANT(COLOR_YUV2BGRA_IYUV),
    JS_CV_CONSTANT(COLOR_YUV2RGBA_I420),
    JS_CV_CONSTANT(COLOR_YUV2BGRA_I420),
    JS_CV_CONSTANT(COLOR_YUV420p2RGBA),
    JS_CV_CONSTANT(COLOR_YUV420p2BGRA),
    JS_CV_CONSTANT(COLOR_YUV2GRAY_420),
    JS_CV_CONSTANT(COLOR_YUV2GRAY_NV21),
    JS_CV_CONSTANT(COLOR_YUV2GRAY_NV12),
    JS_CV_CONSTANT(COLOR_YUV2GRAY_YV12),
    JS_CV_CONSTANT(COLOR_YUV2GRAY_IYUV),
    JS_CV_CONSTANT(COLOR_YUV2GRAY_I420),
    JS_CV_CONSTANT(COLOR_YUV420sp2GRAY),
    JS_CV_CONSTANT(COLOR_YUV420p2GRAY),
    JS_CV_CONSTANT(COLOR_YUV2RGB_UYVY),
    JS_CV_CONSTANT(COLOR_YUV2BGR_UYVY),
    JS_CV_CONSTANT(COLOR_YUV2RGB_Y422),
    JS_CV_CONSTANT(COLOR_YUV2BGR_Y422),
    JS_CV_CONSTANT(COLOR_YUV2RGB_UYNV),
    JS_CV_CONSTANT(COLOR_YUV2BGR_UYNV),
    JS_CV_CONSTANT(COLOR_YUV2RGBA_UYVY),
    JS_CV_CONSTANT(COLOR_YUV2BGRA_UYVY),
    JS_CV_CONSTANT(COLOR_YUV2RGBA_Y422),
    JS_CV_CONSTANT(COLOR_YUV2BGRA_Y422),
    JS_CV_CONSTANT(COLOR_YUV2RGBA_UYNV),
    JS_CV_CONSTANT(COLOR_YUV2BGRA_UYNV),
    JS_CV_CONSTANT(COLOR_YUV2RGB_YUY2),
    JS_CV_CONSTANT(COLOR_YUV2BGR_YUY2),
    JS_CV_CONSTANT(COLOR_YUV2RGB_YVYU),
    JS_CV_CONSTANT(COLOR_YUV2BGR_YVYU),
    JS_CV_CONSTANT(COLOR_YUV2RGB_YUYV),
    JS_CV_CONSTANT(COLOR_YUV2BGR_YUYV),
    JS_CV_CONSTANT(COLOR_YUV2RGB_YUNV),
    JS_CV_CONSTANT(COLOR_YUV2BGR_YUNV),
    JS_CV_CONSTANT(COLOR_YUV2RGBA_YUY2),
    JS_CV_CONSTANT(COLOR_YUV2BGRA_YUY2),
    JS_CV_CONSTANT(COLOR_YUV2RGBA_YVYU),
    JS_CV_CONSTANT(COLOR_YUV2BGRA_YVYU),
    JS_CV_CONSTANT(COLOR_YUV2RGBA_YUYV),
    JS_CV_CONSTANT(COLOR_YUV2BGRA_YUYV),
    JS_CV_CONSTANT(COLOR_YUV2RGBA_YUNV),
    JS_CV_CONSTANT(COLOR_YUV2BGRA_YUNV),
    JS_CV_CONSTANT(COLOR_YUV2GRAY_UYVY),
    JS_CV_CONSTANT(COLOR_YUV2GRAY_YUY2),
    JS_CV_CONSTANT(COLOR_YUV2GRAY_Y422),
    JS_CV_CONSTANT(COLOR_YUV2GRAY_UYNV),
    JS_CV_CONSTANT(COLOR_YUV2GRAY_YVYU),
    JS_CV_CONSTANT(COLOR_YUV2GRAY_YUYV),
    JS_CV_CONSTANT(COLOR_YUV2GRAY_YUNV),
    JS_CV_CONSTANT(COLOR_RGBA2mRGBA),
    JS_CV_CONSTANT(COLOR_mRGBA2RGBA),
    JS_CV_CONSTANT(COLOR_RGB2YUV_I420),
    JS_CV_CONSTANT(COLOR_BGR2YUV_I420),
    JS_CV_CONSTANT(COLOR_RGB2YUV_IYUV),
    JS_CV_CONSTANT(COLOR_BGR2YUV_IYUV),
    JS_CV_CONSTANT(COLOR_RGBA2YUV_I420),
    JS_CV_CONSTANT(COLOR_BGRA2YUV_I420),
    JS_CV_CONSTANT(COLOR_RGBA2YUV_IYUV),
    JS_CV_CONSTANT(COLOR_BGRA2YUV_IYUV),
    JS_CV_CONSTANT(COLOR_RGB2YUV_YV12),
    JS_CV_CONSTANT(COLOR_BGR2YUV_YV12),
    JS_CV_CONSTANT(COLOR_RGBA2YUV_YV12),
    JS_CV_CONSTANT(COLOR_BGRA2YUV_YV12),
    JS_CV_CONSTANT(COLOR_BayerBG2BGR),
    JS_CV_CONSTANT(COLOR_BayerGB2BGR),
    JS_CV_CONSTANT(COLOR_BayerRG2BGR),
    JS_CV_CONSTANT(COLOR_BayerGR2BGR),
    JS_CV_CONSTANT(COLOR_BayerBG2RGB),
    JS_CV_CONSTANT(COLOR_BayerGB2RGB),
    JS_CV_CONSTANT(COLOR_BayerRG2RGB),
    JS_CV_CONSTANT(COLOR_BayerGR2RGB),
    JS_CV_CONSTANT(COLOR_BayerBG2GRAY),
    JS_CV_CONSTANT(COLOR_BayerGB2GRAY),
    JS_CV_CONSTANT(COLOR_BayerRG2GRAY),
    JS_CV_CONSTANT(COLOR_BayerGR2GRAY),
    JS_CV_CONSTANT(COLOR_BayerBG2BGR_VNG),
    JS_CV_CONSTANT(COLOR_BayerGB2BGR_VNG),
    JS_CV_CONSTANT(COLOR_BayerRG2BGR_VNG),
    JS_CV_CONSTANT(COLOR_BayerGR2BGR_VNG),
    JS_CV_CONSTANT(COLOR_BayerBG2RGB_VNG),
    JS_CV_CONSTANT(COLOR_BayerGB2RGB_VNG),
    JS_CV_CONSTANT(COLOR_BayerRG2RGB_VNG),
    JS_CV_CONSTANT(COLOR_BayerGR2RGB_VNG),
    JS_CV_CONSTANT(COLOR_BayerBG2BGR_EA),
    JS_CV_CONSTANT(COLOR_BayerGB2BGR_EA),
    JS_CV_CONSTANT(COLOR_BayerRG2BGR_EA),
    JS_CV_CONSTANT(COLOR_BayerGR2BGR_EA),
    JS_CV_CONSTANT(COLOR_BayerBG2RGB_EA),
    JS_CV_CONSTANT(COLOR_BayerGB2RGB_EA),
    JS_CV_CONSTANT(COLOR_BayerRG2RGB_EA),
    JS_CV_CONSTANT(COLOR_BayerGR2RGB_EA),
    JS_CV_CONSTANT(COLOR_BayerBG2BGRA),
    JS_CV_CONSTANT(COLOR_BayerGB2BGRA),
    JS_CV_CONSTANT(COLOR_BayerRG2BGRA),
    JS_CV_CONSTANT(COLOR_BayerGR2BGRA),
    JS_CV_CONSTANT(COLOR_BayerBG2RGBA),
    JS_CV_CONSTANT(COLOR_BayerGB2RGBA),
    JS_CV_CONSTANT(COLOR_BayerRG2RGBA),
    JS_CV_CONSTANT(COLOR_BayerGR2RGBA),
    JS_CV_CONSTANT(RETR_EXTERNAL),
    JS_CV_CONSTANT(RETR_LIST),
    JS_CV_CONSTANT(RETR_CCOMP),
    JS_CV_CONSTANT(RETR_TREE),
    JS_CV_CONSTANT(RETR_FLOODFILL),
    JS_CV_CONSTANT(CHAIN_APPROX_NONE),
    JS_CV_CONSTANT(CHAIN_APPROX_SIMPLE),
    JS_CV_CONSTANT(CHAIN_APPROX_TC89_L1),
    JS_CV_CONSTANT(CHAIN_APPROX_TC89_KCOS),
    JS_CV_CONSTANT(KMEANS_RANDOM_CENTERS),
    JS_CV_CONSTANT(KMEANS_PP_CENTERS),
    JS_CV_CONSTANT(KMEANS_USE_INITIAL_LABELS),
    JS_PROP_INT32_DEF("TERM_CRITERIA_COUNT", cv::TermCriteria::COUNT, JS_PROP_ENUMERABLE),
    JS_PROP_INT32_DEF("TERM_CRITERIA_MAX_ITER", cv::TermCriteria::MAX_ITER, JS_PROP_ENUMERABLE),
    JS_PROP_INT32_DEF("TERM_CRITERIA_EPS", cv::TermCriteria::EPS, JS_PROP_ENUMERABLE),
    JS_CV_CONSTANT(BORDER_CONSTANT),
    JS_CV_CONSTANT(BORDER_REPLICATE),
    JS_CV_CONSTANT(BORDER_REFLECT),
    JS_CV_CONSTANT(BORDER_WRAP),
    JS_CV_CONSTANT(BORDER_REFLECT_101),
    JS_CV_CONSTANT(BORDER_TRANSPARENT),
    JS_CV_CONSTANT(BORDER_REFLECT101),
    JS_CV_CONSTANT(BORDER_DEFAULT),
    JS_CV_CONSTANT(BORDER_ISOLATED),
    JS_CV_CONSTANT(THRESH_BINARY),
    JS_CV_CONSTANT(THRESH_BINARY_INV),
    JS_CV_CONSTANT(THRESH_TRUNC),
    JS_CV_CONSTANT(THRESH_TOZERO),
    JS_CV_CONSTANT(THRESH_TOZERO_INV),
    JS_CV_CONSTANT(THRESH_MASK),
    JS_CV_CONSTANT(THRESH_OTSU),
    JS_CV_CONSTANT(THRESH_TRIANGLE),
    JS_CV_CONSTANT(CAP_ANY),
#ifdef HAVE_OPENCV_CAP_VFW
    JS_CV_CONSTANT(CAP_VFW),
#endif
    JS_CV_CONSTANT(CAP_V4L),
    JS_CV_CONSTANT(CAP_V4L2),
    JS_CV_CONSTANT(CAP_FIREWIRE),
    JS_CV_CONSTANT(CAP_FIREWARE),
    JS_CV_CONSTANT(CAP_IEEE1394),
    JS_CV_CONSTANT(CAP_DC1394),
    JS_CV_CONSTANT(CAP_CMU1394),
#ifdef HAVE_OPENCV_CAP_VFW
    JS_CV_CONSTANT(CAP_QT),
    JS_CV_CONSTANT(CAP_UNICAP),
#endif
    JS_CV_CONSTANT(CAP_DSHOW),
    JS_CV_CONSTANT(CAP_PVAPI),
#ifdef HAVE_OPENCV_CAP_VFW
    JS_CV_CONSTANT(CAP_OPENNI),
    JS_CV_CONSTANT(CAP_OPENNI_ASUS),
#endif
    JS_CV_CONSTANT(CAP_ANDROID),
    JS_CV_CONSTANT(CAP_XIAPI),
    JS_CV_CONSTANT(CAP_AVFOUNDATION),
#ifdef HAVE_OPENCV_CAP_VFW
    JS_CV_CONSTANT(CAP_GIGANETIX),
#endif
    JS_CV_CONSTANT(CAP_MSMF),
    JS_CV_CONSTANT(CAP_WINRT),
    JS_CV_CONSTANT(CAP_INTELPERC),
    JS_CV_CONSTANT(CAP_OPENNI2),
    JS_CV_CONSTANT(CAP_OPENNI2_ASUS),
    JS_CV_CONSTANT(CAP_GPHOTO2),
    JS_CV_CONSTANT(CAP_GSTREAMER),
    JS_CV_CONSTANT(CAP_FFMPEG),
    JS_CV_CONSTANT(CAP_IMAGES),
    JS_CV_CONSTANT(CAP_ARAVIS),
    JS_CV_CONSTANT(CAP_OPENCV_MJPEG),
    JS_CV_CONSTANT(CAP_INTEL_MFX),
    JS_CV_CONSTANT(CAP_XINE),

    JS_CV_CONSTANT(VIDEOWRITER_PROP_QUALITY),
    JS_CV_CONSTANT(VIDEOWRITER_PROP_FRAMEBYTES),
    JS_CV_CONSTANT(VIDEOWRITER_PROP_NSTRIPES),
    // JS_CV_CONSTANT(VIDEOWRITER_PROP_IS_COLOR),

    JS_CV_CONSTANT(FONT_HERSHEY_SIMPLEX),
    JS_CV_CONSTANT(FONT_HERSHEY_PLAIN),
    JS_CV_CONSTANT(FONT_HERSHEY_DUPLEX),
    JS_CV_CONSTANT(FONT_HERSHEY_COMPLEX),
    JS_CV_CONSTANT(FONT_HERSHEY_TRIPLEX),
    JS_CV_CONSTANT(FONT_HERSHEY_COMPLEX_SMALL),
    JS_CV_CONSTANT(FONT_HERSHEY_SCRIPT_SIMPLEX),
    JS_CV_CONSTANT(FONT_HERSHEY_SCRIPT_COMPLEX),
    JS_CV_CONSTANT(FONT_ITALIC),
    JS_CONSTANT(HIER_NEXT),
    JS_CONSTANT(HIER_PREV),
    JS_CONSTANT(HIER_CHILD),
    JS_CONSTANT(HIER_PARENT),
    JS_CV_CONSTANT(HOUGH_STANDARD),
    JS_CV_CONSTANT(HOUGH_PROBABILISTIC),
    JS_CV_CONSTANT(HOUGH_MULTI_SCALE),
    JS_CV_CONSTANT(HOUGH_GRADIENT),
    JS_CV_CONSTANT(HOUGH_GRADIENT_ALT),
    JS_CV_CONSTANT(INTER_NEAREST),
    JS_CV_CONSTANT(INTER_LINEAR),
    JS_CV_CONSTANT(INTER_CUBIC),
    JS_CV_CONSTANT(INTER_AREA),
    JS_CV_CONSTANT(INTER_LANCZOS4),
    JS_CV_CONSTANT(INTER_LINEAR_EXACT),
    JS_CV_CONSTANT(INTER_MAX),
    JS_CV_CONSTANT(CONTOURS_MATCH_I1),
    JS_CV_CONSTANT(CONTOURS_MATCH_I2),
    JS_CV_CONSTANT(CONTOURS_MATCH_I3),
    JS_CV_CONSTANT(ACCESS_READ),
    JS_CV_CONSTANT(ACCESS_WRITE),
    JS_CV_CONSTANT(ACCESS_RW),
    JS_CV_CONSTANT(ACCESS_MASK),
    JS_CV_CONSTANT(ACCESS_FAST),
    JS_CV_CONSTANT(USAGE_DEFAULT),
    JS_CV_CONSTANT(USAGE_ALLOCATE_HOST_MEMORY),
    JS_CV_CONSTANT(USAGE_ALLOCATE_DEVICE_MEMORY),
    JS_CV_CONSTANT(USAGE_ALLOCATE_SHARED_MEMORY),
    JS_CV_CONSTANT(IMREAD_UNCHANGED),
    JS_CV_CONSTANT(IMREAD_GRAYSCALE),
    JS_CV_CONSTANT(IMREAD_COLOR),
    JS_CV_CONSTANT(IMREAD_ANYDEPTH),
    JS_CV_CONSTANT(IMREAD_ANYCOLOR),
    JS_CV_CONSTANT(IMREAD_LOAD_GDAL),
    JS_CV_CONSTANT(IMREAD_REDUCED_GRAYSCALE_2),
    JS_CV_CONSTANT(IMREAD_REDUCED_COLOR_2),
    JS_CV_CONSTANT(IMREAD_REDUCED_GRAYSCALE_4),
    JS_CV_CONSTANT(IMREAD_REDUCED_COLOR_4),
    JS_CV_CONSTANT(IMREAD_REDUCED_GRAYSCALE_8),
    JS_CV_CONSTANT(IMREAD_REDUCED_COLOR_8),
    JS_CV_CONSTANT(IMREAD_IGNORE_ORIENTATION),

    JS_CV_CONSTANT(IMWRITE_JPEG_QUALITY),
    JS_CV_CONSTANT(IMWRITE_JPEG_PROGRESSIVE),
    JS_CV_CONSTANT(IMWRITE_JPEG_OPTIMIZE),
    JS_CV_CONSTANT(IMWRITE_JPEG_RST_INTERVAL),
    JS_CV_CONSTANT(IMWRITE_JPEG_LUMA_QUALITY),
    JS_CV_CONSTANT(IMWRITE_JPEG_CHROMA_QUALITY),
    JS_CV_CONSTANT(IMWRITE_PNG_COMPRESSION),
    JS_CV_CONSTANT(IMWRITE_PNG_STRATEGY),
    JS_CV_CONSTANT(IMWRITE_PNG_BILEVEL),
    JS_CV_CONSTANT(IMWRITE_PXM_BINARY),
    JS_CV_CONSTANT(IMWRITE_EXR_TYPE),
    JS_CV_CONSTANT(IMWRITE_WEBP_QUALITY),
    JS_CV_CONSTANT(IMWRITE_PAM_TUPLETYPE),
    JS_CV_CONSTANT(IMWRITE_TIFF_RESUNIT),
    JS_CV_CONSTANT(IMWRITE_TIFF_XDPI),
    JS_CV_CONSTANT(IMWRITE_TIFF_YDPI),
    JS_CV_CONSTANT(IMWRITE_TIFF_COMPRESSION),
    JS_CV_CONSTANT(IMWRITE_JPEG2000_COMPRESSION_X1000),
    JS_CV_CONSTANT(IMWRITE_EXR_TYPE_HALF),
    JS_CV_CONSTANT(IMWRITE_EXR_TYPE_FLOAT),
    JS_CV_CONSTANT(IMWRITE_PNG_STRATEGY_DEFAULT),
    JS_CV_CONSTANT(IMWRITE_PNG_STRATEGY_FILTERED),
    JS_CV_CONSTANT(IMWRITE_PNG_STRATEGY_HUFFMAN_ONLY),
    JS_CV_CONSTANT(IMWRITE_PNG_STRATEGY_RLE),
    JS_CV_CONSTANT(IMWRITE_PNG_STRATEGY_FIXED),
    JS_CV_CONSTANT(IMWRITE_PAM_FORMAT_NULL),
    JS_CV_CONSTANT(IMWRITE_PAM_FORMAT_BLACKANDWHITE),
    JS_CV_CONSTANT(IMWRITE_PAM_FORMAT_GRAYSCALE),
    JS_CV_CONSTANT(IMWRITE_PAM_FORMAT_GRAYSCALE_ALPHA),
    JS_CV_CONSTANT(IMWRITE_PAM_FORMAT_RGB),
    JS_CV_CONSTANT(IMWRITE_PAM_FORMAT_RGB_ALPHA),
    JS_CV_CONSTANT(FILLED),
    JS_CV_CONSTANT(LINE_8),
    JS_CV_CONSTANT(LINE_AA),
    JS_CV_CONSTANT(LSD_REFINE_NONE),
    JS_CV_CONSTANT(LSD_REFINE_STD),
    JS_CV_CONSTANT(LSD_REFINE_ADV),
#if CV_VERSION_MAJOR * 100 + CV_VERSION_MINOR >= 411
    JS_CV_CONSTANT(CAP_PROP_ANDROID_DEVICE_TORCH),
#endif
    JS_CV_CONSTANT(CAP_PROP_APERTURE),
    JS_CV_CONSTANT(CAP_PROP_ARAVIS_AUTOTRIGGER),
    JS_CV_CONSTANT(CAP_PROP_AUDIO_BASE_INDEX),
    JS_CV_CONSTANT(CAP_PROP_AUDIO_DATA_DEPTH),
    JS_CV_CONSTANT(CAP_PROP_AUDIO_POS),
    JS_CV_CONSTANT(CAP_PROP_AUDIO_SAMPLES_PER_SECOND),
    JS_CV_CONSTANT(CAP_PROP_AUDIO_SHIFT_NSEC),
    JS_CV_CONSTANT(CAP_PROP_AUDIO_STREAM),
    JS_CV_CONSTANT(CAP_PROP_AUDIO_SYNCHRONIZE),
    JS_CV_CONSTANT(CAP_PROP_AUDIO_TOTAL_CHANNELS),
    JS_CV_CONSTANT(CAP_PROP_AUDIO_TOTAL_STREAMS),
    JS_CV_CONSTANT(CAP_PROP_AUTOFOCUS),
    JS_CV_CONSTANT(CAP_PROP_AUTO_EXPOSURE),
    JS_CV_CONSTANT(CAP_PROP_AUTO_WB),
    JS_CV_CONSTANT(CAP_PROP_BACKEND),
    JS_CV_CONSTANT(CAP_PROP_BACKLIGHT),
    JS_CV_CONSTANT(CAP_PROP_BITRATE),
    JS_CV_CONSTANT(CAP_PROP_BRIGHTNESS),
    JS_CV_CONSTANT(CAP_PROP_BUFFERSIZE),
    JS_CV_CONSTANT(CAP_PROP_CHANNEL),
    JS_CV_CONSTANT(CAP_PROP_CODEC_EXTRADATA_INDEX),
    JS_CV_CONSTANT(CAP_PROP_CODEC_PIXEL_FORMAT),
    JS_CV_CONSTANT(CAP_PROP_CONTRAST),
    JS_CV_CONSTANT(CAP_PROP_CONVERT_RGB),
    JS_CV_CONSTANT(CAP_PROP_DC1394_MAX),
    JS_CV_CONSTANT(CAP_PROP_DC1394_MODE_AUTO),
    JS_CV_CONSTANT(CAP_PROP_DC1394_MODE_MANUAL),
    JS_CV_CONSTANT(CAP_PROP_DC1394_MODE_ONE_PUSH_AUTO),
    JS_CV_CONSTANT(CAP_PROP_DC1394_OFF),
#if CV_VERSION_MAJOR * 100 + CV_VERSION_MINOR >= 411
    JS_CV_CONSTANT(CAP_PROP_DTS_DELAY),
#endif
    JS_CV_CONSTANT(CAP_PROP_EXPOSURE),
    JS_CV_CONSTANT(CAP_PROP_EXPOSUREPROGRAM),
    JS_CV_CONSTANT(CAP_PROP_FOCUS),
    JS_CV_CONSTANT(CAP_PROP_FORMAT),
    JS_CV_CONSTANT(CAP_PROP_FOURCC),
    JS_CV_CONSTANT(CAP_PROP_FPS),
    JS_CV_CONSTANT(CAP_PROP_FRAME_COUNT),
    JS_CV_CONSTANT(CAP_PROP_FRAME_HEIGHT),
    JS_CV_CONSTANT(CAP_PROP_FRAME_TYPE),
    JS_CV_CONSTANT(CAP_PROP_FRAME_WIDTH),
    JS_CV_CONSTANT(CAP_PROP_GAIN),
    JS_CV_CONSTANT(CAP_PROP_GAMMA),
#if CV_VERSION_MAJOR <= 4
    /* Typo aliases in pre-5.x sources, dropped by OpenCV 5.0 itself. */
    JS_CV_CONSTANT(CAP_PROP_GIGA_FRAME_HEIGH_MAX),
#endif
    JS_CV_CONSTANT(CAP_PROP_GIGA_FRAME_OFFSET_X),
    JS_CV_CONSTANT(CAP_PROP_GIGA_FRAME_OFFSET_Y),
#if CV_VERSION_MAJOR <= 4
    JS_CV_CONSTANT(CAP_PROP_GIGA_FRAME_SENS_HEIGH),
#endif
    JS_CV_CONSTANT(CAP_PROP_GIGA_FRAME_SENS_WIDTH),
    JS_CV_CONSTANT(CAP_PROP_GIGA_FRAME_WIDTH_MAX),
    JS_CV_CONSTANT(CAP_PROP_GPHOTO2_COLLECT_MSGS),
    JS_CV_CONSTANT(CAP_PROP_GPHOTO2_FLUSH_MSGS),
    JS_CV_CONSTANT(CAP_PROP_GPHOTO2_PREVIEW),
    JS_CV_CONSTANT(CAP_PROP_GPHOTO2_RELOAD_CONFIG),
    JS_CV_CONSTANT(CAP_PROP_GPHOTO2_RELOAD_ON_CHANGE),
    JS_CV_CONSTANT(CAP_PROP_GPHOTO2_WIDGET_ENUMERATE),
    JS_CV_CONSTANT(CAP_PROP_GSTREAMER_QUEUE_LENGTH),
    JS_CV_CONSTANT(CAP_PROP_GUID),
    JS_CV_CONSTANT(CAP_PROP_HUE),
    JS_CV_CONSTANT(CAP_PROP_HW_ACCELERATION),
    JS_CV_CONSTANT(CAP_PROP_HW_ACCELERATION_USE_OPENCL),
    JS_CV_CONSTANT(CAP_PROP_HW_DEVICE),
    JS_CV_CONSTANT(CAP_PROP_IMAGES_BASE),
    JS_CV_CONSTANT(CAP_PROP_IMAGES_LAST),
    JS_CV_CONSTANT(CAP_PROP_INTELPERC_DEPTH_CONFIDENCE_THRESHOLD),
    JS_CV_CONSTANT(CAP_PROP_INTELPERC_DEPTH_FOCAL_LENGTH_HORZ),
    JS_CV_CONSTANT(CAP_PROP_INTELPERC_DEPTH_FOCAL_LENGTH_VERT),
    JS_CV_CONSTANT(CAP_PROP_INTELPERC_DEPTH_LOW_CONFIDENCE_VALUE),
    JS_CV_CONSTANT(CAP_PROP_INTELPERC_DEPTH_SATURATION_VALUE),
    JS_CV_CONSTANT(CAP_PROP_INTELPERC_PROFILE_COUNT),
    JS_CV_CONSTANT(CAP_PROP_INTELPERC_PROFILE_IDX),
    JS_CV_CONSTANT(CAP_PROP_IOS_DEVICE_EXPOSURE),
    JS_CV_CONSTANT(CAP_PROP_IOS_DEVICE_FLASH),
    JS_CV_CONSTANT(CAP_PROP_IOS_DEVICE_FOCUS),
    JS_CV_CONSTANT(CAP_PROP_IOS_DEVICE_TORCH),
    JS_CV_CONSTANT(CAP_PROP_IOS_DEVICE_WHITEBALANCE),
    JS_CV_CONSTANT(CAP_PROP_IRIS),
    JS_CV_CONSTANT(CAP_PROP_ISO_SPEED),
    JS_CV_CONSTANT(CAP_PROP_LRF_HAS_KEY_FRAME),
    JS_CV_CONSTANT(CAP_PROP_MODE),
    JS_CV_CONSTANT(CAP_PROP_MONOCHROME),
    JS_CV_CONSTANT(CAP_PROP_N_THREADS),
    //    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_COLOR_DISTORTION_K1),
    //    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_COLOR_DISTORTION_K2),
    //    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_COLOR_DISTORTION_K3),
    //    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_COLOR_DISTORTION_K4),
    //    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_COLOR_DISTORTION_K5),
    //    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_COLOR_DISTORTION_K6),
    //    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_COLOR_DISTORTION_P1),
    //    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_COLOR_DISTORTION_P2),
    //    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_DEPTH_FPS),
    //    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_DEPTH_HEIGHT),
    //    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_DEPTH_POS_MSEC),
    //    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_DEPTH_WIDTH),
    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_INTRINSIC_CX),
    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_INTRINSIC_CY),
    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_INTRINSIC_FX),
    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_INTRINSIC_FY),
    //    JS_CV_CONSTANT(CAP_PROP_OBSENSOR_RGB_POS_MSEC),
    JS_CV_CONSTANT(CAP_PROP_OPENNI2_MIRROR),
    JS_CV_CONSTANT(CAP_PROP_OPENNI2_SYNC),
    JS_CV_CONSTANT(CAP_PROP_OPENNI_APPROX_FRAME_SYNC),
    JS_CV_CONSTANT(CAP_PROP_OPENNI_BASELINE),
    JS_CV_CONSTANT(CAP_PROP_OPENNI_CIRCLE_BUFFER),
    JS_CV_CONSTANT(CAP_PROP_OPENNI_FOCAL_LENGTH),
    JS_CV_CONSTANT(CAP_PROP_OPENNI_FRAME_MAX_DEPTH),
    JS_CV_CONSTANT(CAP_PROP_OPENNI_GENERATOR_PRESENT),
    JS_CV_CONSTANT(CAP_PROP_OPENNI_MAX_BUFFER_SIZE),
    JS_CV_CONSTANT(CAP_PROP_OPENNI_MAX_TIME_DURATION),
    JS_CV_CONSTANT(CAP_PROP_OPENNI_OUTPUT_MODE),
    JS_CV_CONSTANT(CAP_PROP_OPENNI_REGISTRATION),
    JS_CV_CONSTANT(CAP_PROP_OPENNI_REGISTRATION_ON),
    JS_CV_CONSTANT(CAP_PROP_OPEN_TIMEOUT_MSEC),
    JS_CV_CONSTANT(CAP_PROP_ORIENTATION_AUTO),
    JS_CV_CONSTANT(CAP_PROP_ORIENTATION_META),
    JS_CV_CONSTANT(CAP_PROP_PAN),
    JS_CV_CONSTANT(CAP_PROP_POS_AVI_RATIO),
    JS_CV_CONSTANT(CAP_PROP_POS_FRAMES),
    JS_CV_CONSTANT(CAP_PROP_POS_MSEC),
#if CV_VERSION_MAJOR * 100 + CV_VERSION_MINOR >= 411
    JS_CV_CONSTANT(CAP_PROP_PTS),
#endif
    JS_CV_CONSTANT(CAP_PROP_PVAPI_BINNINGX),
    JS_CV_CONSTANT(CAP_PROP_PVAPI_BINNINGY),
    JS_CV_CONSTANT(CAP_PROP_PVAPI_DECIMATIONHORIZONTAL),
    JS_CV_CONSTANT(CAP_PROP_PVAPI_DECIMATIONVERTICAL),
    JS_CV_CONSTANT(CAP_PROP_PVAPI_FRAMESTARTTRIGGERMODE),
    JS_CV_CONSTANT(CAP_PROP_PVAPI_MULTICASTIP),
    JS_CV_CONSTANT(CAP_PROP_PVAPI_PIXELFORMAT),
    JS_CV_CONSTANT(CAP_PROP_READ_TIMEOUT_MSEC),
    JS_CV_CONSTANT(CAP_PROP_RECTIFICATION),
    JS_CV_CONSTANT(CAP_PROP_ROLL),
    JS_CV_CONSTANT(CAP_PROP_SAR_DEN),
    JS_CV_CONSTANT(CAP_PROP_SAR_NUM),
    JS_CV_CONSTANT(CAP_PROP_SATURATION),
    JS_CV_CONSTANT(CAP_PROP_SETTINGS),
    JS_CV_CONSTANT(CAP_PROP_SHARPNESS),
    JS_CV_CONSTANT(CAP_PROP_SPEED),
    JS_CV_CONSTANT(CAP_PROP_STREAM_OPEN_TIME_USEC),
    JS_CV_CONSTANT(CAP_PROP_TEMPERATURE),
    JS_CV_CONSTANT(CAP_PROP_TILT),
    JS_CV_CONSTANT(CAP_PROP_TRIGGER),
    JS_CV_CONSTANT(CAP_PROP_TRIGGER_DELAY),
    JS_CV_CONSTANT(CAP_PROP_VIDEO_STREAM),
    JS_CV_CONSTANT(CAP_PROP_VIDEO_TOTAL_CHANNELS),
    JS_CV_CONSTANT(CAP_PROP_VIEWFINDER),
    JS_CV_CONSTANT(CAP_PROP_WB_TEMPERATURE),
    JS_CV_CONSTANT(CAP_PROP_WHITE_BALANCE_BLUE_U),
    JS_CV_CONSTANT(CAP_PROP_WHITE_BALANCE_RED_V),
    JS_CV_CONSTANT(CAP_PROP_XI_ACQ_BUFFER_SIZE),
    JS_CV_CONSTANT(CAP_PROP_XI_ACQ_BUFFER_SIZE_UNIT),
    JS_CV_CONSTANT(CAP_PROP_XI_ACQ_FRAME_BURST_COUNT),
    JS_CV_CONSTANT(CAP_PROP_XI_ACQ_TIMING_MODE),
    JS_CV_CONSTANT(CAP_PROP_XI_ACQ_TRANSPORT_BUFFER_COMMIT),
    JS_CV_CONSTANT(CAP_PROP_XI_ACQ_TRANSPORT_BUFFER_SIZE),
    JS_CV_CONSTANT(CAP_PROP_XI_AEAG),
    JS_CV_CONSTANT(CAP_PROP_XI_AEAG_LEVEL),
    JS_CV_CONSTANT(CAP_PROP_XI_AEAG_ROI_HEIGHT),
    JS_CV_CONSTANT(CAP_PROP_XI_AEAG_ROI_OFFSET_X),
    JS_CV_CONSTANT(CAP_PROP_XI_AEAG_ROI_OFFSET_Y),
    JS_CV_CONSTANT(CAP_PROP_XI_AEAG_ROI_WIDTH),
    JS_CV_CONSTANT(CAP_PROP_XI_AE_MAX_LIMIT),
    JS_CV_CONSTANT(CAP_PROP_XI_AG_MAX_LIMIT),
    JS_CV_CONSTANT(CAP_PROP_XI_APPLY_CMS),
    JS_CV_CONSTANT(CAP_PROP_XI_AUTO_BANDWIDTH_CALCULATION),
    JS_CV_CONSTANT(CAP_PROP_XI_AUTO_WB),
    JS_CV_CONSTANT(CAP_PROP_XI_AVAILABLE_BANDWIDTH),
    JS_CV_CONSTANT(CAP_PROP_XI_BINNING_HORIZONTAL),
    JS_CV_CONSTANT(CAP_PROP_XI_BINNING_PATTERN),
    JS_CV_CONSTANT(CAP_PROP_XI_BINNING_SELECTOR),
    JS_CV_CONSTANT(CAP_PROP_XI_BINNING_VERTICAL),
    JS_CV_CONSTANT(CAP_PROP_XI_BPC),
    JS_CV_CONSTANT(CAP_PROP_XI_BUFFERS_QUEUE_SIZE),
    JS_CV_CONSTANT(CAP_PROP_XI_BUFFER_POLICY),
    JS_CV_CONSTANT(CAP_PROP_XI_CC_MATRIX_00),
    JS_CV_CONSTANT(CAP_PROP_XI_CC_MATRIX_01),
    JS_CV_CONSTANT(CAP_PROP_XI_CC_MATRIX_02),
    JS_CV_CONSTANT(CAP_PROP_XI_CC_MATRIX_03),
    JS_CV_CONSTANT(CAP_PROP_XI_CC_MATRIX_10),
    JS_CV_CONSTANT(CAP_PROP_XI_CC_MATRIX_11),
    JS_CV_CONSTANT(CAP_PROP_XI_CC_MATRIX_12),
    JS_CV_CONSTANT(CAP_PROP_XI_CC_MATRIX_13),
    JS_CV_CONSTANT(CAP_PROP_XI_CC_MATRIX_20),
    JS_CV_CONSTANT(CAP_PROP_XI_CC_MATRIX_21),
    JS_CV_CONSTANT(CAP_PROP_XI_CC_MATRIX_22),
    JS_CV_CONSTANT(CAP_PROP_XI_CC_MATRIX_23),
    JS_CV_CONSTANT(CAP_PROP_XI_CC_MATRIX_30),
    JS_CV_CONSTANT(CAP_PROP_XI_CC_MATRIX_31),
    JS_CV_CONSTANT(CAP_PROP_XI_CC_MATRIX_32),
    JS_CV_CONSTANT(CAP_PROP_XI_CC_MATRIX_33),
    JS_CV_CONSTANT(CAP_PROP_XI_CHIP_TEMP),
    JS_CV_CONSTANT(CAP_PROP_XI_CMS),
    JS_CV_CONSTANT(CAP_PROP_XI_COLOR_FILTER_ARRAY),
    JS_CV_CONSTANT(CAP_PROP_XI_COLUMN_FPN_CORRECTION),
    JS_CV_CONSTANT(CAP_PROP_XI_COOLING),
    JS_CV_CONSTANT(CAP_PROP_XI_COUNTER_SELECTOR),
    JS_CV_CONSTANT(CAP_PROP_XI_COUNTER_VALUE),
    JS_CV_CONSTANT(CAP_PROP_XI_DATA_FORMAT),
    JS_CV_CONSTANT(CAP_PROP_XI_DEBOUNCE_EN),
    JS_CV_CONSTANT(CAP_PROP_XI_DEBOUNCE_POL),
    JS_CV_CONSTANT(CAP_PROP_XI_DEBOUNCE_T0),
    JS_CV_CONSTANT(CAP_PROP_XI_DEBOUNCE_T1),
    JS_CV_CONSTANT(CAP_PROP_XI_DEBUG_LEVEL),
    JS_CV_CONSTANT(CAP_PROP_XI_DECIMATION_HORIZONTAL),
    JS_CV_CONSTANT(CAP_PROP_XI_DECIMATION_PATTERN),
    JS_CV_CONSTANT(CAP_PROP_XI_DECIMATION_SELECTOR),
    JS_CV_CONSTANT(CAP_PROP_XI_DECIMATION_VERTICAL),
    JS_CV_CONSTANT(CAP_PROP_XI_DEFAULT_CC_MATRIX),
    JS_CV_CONSTANT(CAP_PROP_XI_DEVICE_MODEL_ID),
    JS_CV_CONSTANT(CAP_PROP_XI_DEVICE_RESET),
    JS_CV_CONSTANT(CAP_PROP_XI_DEVICE_SN),
    JS_CV_CONSTANT(CAP_PROP_XI_DOWNSAMPLING),
    JS_CV_CONSTANT(CAP_PROP_XI_DOWNSAMPLING_TYPE),
    JS_CV_CONSTANT(CAP_PROP_XI_EXPOSURE),
    JS_CV_CONSTANT(CAP_PROP_XI_EXPOSURE_BURST_COUNT),
    JS_CV_CONSTANT(CAP_PROP_XI_EXP_PRIORITY),
    JS_CV_CONSTANT(CAP_PROP_XI_FFS_ACCESS_KEY),
    JS_CV_CONSTANT(CAP_PROP_XI_FFS_FILE_ID),
    JS_CV_CONSTANT(CAP_PROP_XI_FFS_FILE_SIZE),
    JS_CV_CONSTANT(CAP_PROP_XI_FRAMERATE),
    JS_CV_CONSTANT(CAP_PROP_XI_FREE_FFS_SIZE),
    JS_CV_CONSTANT(CAP_PROP_XI_GAIN),
    JS_CV_CONSTANT(CAP_PROP_XI_GAIN_SELECTOR),
    JS_CV_CONSTANT(CAP_PROP_XI_GAMMAC),
    JS_CV_CONSTANT(CAP_PROP_XI_GAMMAY),
    JS_CV_CONSTANT(CAP_PROP_XI_GPI_LEVEL),
    JS_CV_CONSTANT(CAP_PROP_XI_GPI_MODE),
    JS_CV_CONSTANT(CAP_PROP_XI_GPI_SELECTOR),
    JS_CV_CONSTANT(CAP_PROP_XI_GPO_MODE),
    JS_CV_CONSTANT(CAP_PROP_XI_GPO_SELECTOR),
    JS_CV_CONSTANT(CAP_PROP_XI_HDR),
    JS_CV_CONSTANT(CAP_PROP_XI_HDR_KNEEPOINT_COUNT),
    JS_CV_CONSTANT(CAP_PROP_XI_HDR_T1),
    JS_CV_CONSTANT(CAP_PROP_XI_HDR_T2),
    JS_CV_CONSTANT(CAP_PROP_XI_HEIGHT),
    JS_CV_CONSTANT(CAP_PROP_XI_HOUS_BACK_SIDE_TEMP),
    JS_CV_CONSTANT(CAP_PROP_XI_HOUS_TEMP),
    JS_CV_CONSTANT(CAP_PROP_XI_HW_REVISION),
    JS_CV_CONSTANT(CAP_PROP_XI_IMAGE_BLACK_LEVEL),
    JS_CV_CONSTANT(CAP_PROP_XI_IMAGE_DATA_BIT_DEPTH),
    JS_CV_CONSTANT(CAP_PROP_XI_IMAGE_DATA_FORMAT),
    JS_CV_CONSTANT(CAP_PROP_XI_IMAGE_DATA_FORMAT_RGB32_ALPHA),
    JS_CV_CONSTANT(CAP_PROP_XI_IMAGE_IS_COLOR),
    JS_CV_CONSTANT(CAP_PROP_XI_IMAGE_PAYLOAD_SIZE),
    JS_CV_CONSTANT(CAP_PROP_XI_IS_COOLED),
    JS_CV_CONSTANT(CAP_PROP_XI_IS_DEVICE_EXIST),
    JS_CV_CONSTANT(CAP_PROP_XI_KNEEPOINT1),
    JS_CV_CONSTANT(CAP_PROP_XI_KNEEPOINT2),
    JS_CV_CONSTANT(CAP_PROP_XI_LED_MODE),
    JS_CV_CONSTANT(CAP_PROP_XI_LED_SELECTOR),
    JS_CV_CONSTANT(CAP_PROP_XI_LENS_APERTURE_VALUE),
    JS_CV_CONSTANT(CAP_PROP_XI_LENS_FEATURE),
    JS_CV_CONSTANT(CAP_PROP_XI_LENS_FEATURE_SELECTOR),
    JS_CV_CONSTANT(CAP_PROP_XI_LENS_FOCAL_LENGTH),
    JS_CV_CONSTANT(CAP_PROP_XI_LENS_FOCUS_DISTANCE),
    JS_CV_CONSTANT(CAP_PROP_XI_LENS_FOCUS_MOVE),
    JS_CV_CONSTANT(CAP_PROP_XI_LENS_FOCUS_MOVEMENT_VALUE),
    JS_CV_CONSTANT(CAP_PROP_XI_LENS_MODE),
    JS_CV_CONSTANT(CAP_PROP_XI_LIMIT_BANDWIDTH),
    JS_CV_CONSTANT(CAP_PROP_XI_LUT_EN),
    JS_CV_CONSTANT(CAP_PROP_XI_LUT_INDEX),
    JS_CV_CONSTANT(CAP_PROP_XI_LUT_VALUE),
    JS_CV_CONSTANT(CAP_PROP_XI_MANUAL_WB),
    JS_CV_CONSTANT(CAP_PROP_XI_OFFSET_X),
    JS_CV_CONSTANT(CAP_PROP_XI_OFFSET_Y),
    JS_CV_CONSTANT(CAP_PROP_XI_OUTPUT_DATA_BIT_DEPTH),
    JS_CV_CONSTANT(CAP_PROP_XI_OUTPUT_DATA_PACKING),
    JS_CV_CONSTANT(CAP_PROP_XI_OUTPUT_DATA_PACKING_TYPE),
    JS_CV_CONSTANT(CAP_PROP_XI_RECENT_FRAME),
    JS_CV_CONSTANT(CAP_PROP_XI_REGION_MODE),
    JS_CV_CONSTANT(CAP_PROP_XI_REGION_SELECTOR),
    JS_CV_CONSTANT(CAP_PROP_XI_ROW_FPN_CORRECTION),
    JS_CV_CONSTANT(CAP_PROP_XI_SENSOR_BOARD_TEMP),
    JS_CV_CONSTANT(CAP_PROP_XI_SENSOR_CLOCK_FREQ_HZ),
    JS_CV_CONSTANT(CAP_PROP_XI_SENSOR_CLOCK_FREQ_INDEX),
    JS_CV_CONSTANT(CAP_PROP_XI_SENSOR_DATA_BIT_DEPTH),
    JS_CV_CONSTANT(CAP_PROP_XI_SENSOR_FEATURE_SELECTOR),
    JS_CV_CONSTANT(CAP_PROP_XI_SENSOR_FEATURE_VALUE),
    JS_CV_CONSTANT(CAP_PROP_XI_SENSOR_MODE),
    JS_CV_CONSTANT(CAP_PROP_XI_SENSOR_OUTPUT_CHANNEL_COUNT),
    JS_CV_CONSTANT(CAP_PROP_XI_SENSOR_TAPS),
    JS_CV_CONSTANT(CAP_PROP_XI_SHARPNESS),
    JS_CV_CONSTANT(CAP_PROP_XI_SHUTTER_TYPE),
    JS_CV_CONSTANT(CAP_PROP_XI_TARGET_TEMP),
    JS_CV_CONSTANT(CAP_PROP_XI_TEST_PATTERN),
    JS_CV_CONSTANT(CAP_PROP_XI_TEST_PATTERN_GENERATOR_SELECTOR),
    JS_CV_CONSTANT(CAP_PROP_XI_TIMEOUT),
    JS_CV_CONSTANT(CAP_PROP_XI_TRANSPORT_PIXEL_FORMAT),
    JS_CV_CONSTANT(CAP_PROP_XI_TRG_DELAY),
    JS_CV_CONSTANT(CAP_PROP_XI_TRG_SELECTOR),
    JS_CV_CONSTANT(CAP_PROP_XI_TRG_SOFTWARE),
    JS_CV_CONSTANT(CAP_PROP_XI_TRG_SOURCE),
    JS_CV_CONSTANT(CAP_PROP_XI_TS_RST_MODE),
    JS_CV_CONSTANT(CAP_PROP_XI_TS_RST_SOURCE),
    JS_CV_CONSTANT(CAP_PROP_XI_USED_FFS_SIZE),
    JS_CV_CONSTANT(CAP_PROP_XI_WB_KB),
    JS_CV_CONSTANT(CAP_PROP_XI_WB_KG),
    JS_CV_CONSTANT(CAP_PROP_XI_WB_KR),
    JS_CV_CONSTANT(CAP_PROP_XI_WIDTH),
    JS_CV_CONSTANT(CAP_PROP_ZOOM),
    JS_CV_CONSTANT(CV__CAP_PROP_LATEST),

    JS_CV_CONSTANT(COLORMAP_AUTUMN),
    JS_CV_CONSTANT(COLORMAP_BONE),
    JS_CV_CONSTANT(COLORMAP_JET),
    JS_CV_CONSTANT(COLORMAP_WINTER),
    JS_CV_CONSTANT(COLORMAP_RAINBOW),
    JS_CV_CONSTANT(COLORMAP_OCEAN),
    JS_CV_CONSTANT(COLORMAP_SUMMER),
    JS_CV_CONSTANT(COLORMAP_SPRING),
    JS_CV_CONSTANT(COLORMAP_COOL),
    JS_CV_CONSTANT(COLORMAP_HSV),
    JS_CV_CONSTANT(COLORMAP_PINK),
    JS_CV_CONSTANT(COLORMAP_HOT),
    JS_CV_CONSTANT(COLORMAP_PARULA),
    JS_CV_CONSTANT(COLORMAP_MAGMA),
    JS_CV_CONSTANT(COLORMAP_INFERNO),
    JS_CV_CONSTANT(COLORMAP_PLASMA),
    JS_CV_CONSTANT(COLORMAP_VIRIDIS),
    JS_CV_CONSTANT(COLORMAP_CIVIDIS),
    JS_CV_CONSTANT(COLORMAP_TWILIGHT),
    JS_CV_CONSTANT(COLORMAP_TWILIGHT_SHIFTED),
    JS_CV_CONSTANT(COLORMAP_TURBO),

    JS_PROP_INT32_DEF("DEFAULT", 0, JS_PROP_ENUMERABLE),
    JS_PROP_INT32_DEF("DRAW_OVER_OUTIMG", 1, JS_PROP_ENUMERABLE),
    JS_PROP_INT32_DEF("NOT_DRAW_SINGLE_POINTS", 2, JS_PROP_ENUMERABLE),
    JS_PROP_INT32_DEF("DRAW_RICH_KEYPOINTS", 4, JS_PROP_ENUMERABLE),

    JS_CONSTANT(ALIGN_CENTER),
    JS_CONSTANT(ALIGN_LEFT),
    JS_CONSTANT(ALIGN_RIGHT),
    JS_CONSTANT(ALIGN_HORIZONTAL),
    JS_CONSTANT(ALIGN_MIDDLE),
    JS_CONSTANT(ALIGN_TOP),
    JS_CONSTANT(ALIGN_BOTTOM),
    JS_CONSTANT(ALIGN_VERTICAL),

    JS_CV_CONSTANT(ADAPTIVE_THRESH_MEAN_C),
    JS_CV_CONSTANT(ADAPTIVE_THRESH_GAUSSIAN_C),

    JS_CV_CONSTANT(RANSAC),

};

/*JSClassDef js_exception_class = {
    .class_name = "Exception",
    .finalizer = js_exception_finalizer,
};*/

const JSCFunctionListEntry js_exception_proto_funcs[] = {
    JS_DELETE_DEF,
    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "cv::Exception", JS_PROP_CONFIGURABLE),
};

extern "C" int
js_cv_init(JSContext* ctx, JSModuleDef* m) {
  JSAtom atom;
  JSValue cvObj, g = JS_GetGlobalObject(ctx);

  JSValue error_proto = js_global_prototype(ctx, "Error");
  exception_proto = JS_NewObjectProto(ctx, error_proto);
  JS_FreeValue(ctx, error_proto);

  JS_SetPropertyFunctionList(ctx, exception_proto, js_exception_proto_funcs, countof(js_exception_proto_funcs));

  exception_class = JS_NewObjectProto(ctx, JS_NULL); // JS_NewCFunction2(ctx, js_exception_constructor,
                                                     // "Exception", 1, JS_CFUNC_constructor, 0);

  JS_SetConstructor(ctx, exception_class, exception_proto);

  // Create Scalar constructor manually (to attach static methods)
  JSValue scalar_ctor = JS_NewCFunctionMagic(ctx, js_cv_other, "Scalar", 0, JS_CFUNC_constructor_or_func_magic, OTHER_SCALAR);
  JSValue scalar_all = JS_NewCFunctionMagic(ctx, js_cv_other, "all", 1, JS_CFUNC_generic_magic, OTHER_SCALAR_ALL);
  JS_DefinePropertyValue(ctx, scalar_ctor, JS_NewAtom(ctx, "all"), scalar_all, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);

  if(m) {
    JS_SetModuleExport(ctx, m, "Exception", exception_class);
    JS_SetModuleExport(ctx, m, "Scalar", scalar_ctor);
    JS_SetModuleExportList(ctx, m, js_cv_static_funcs.data(), js_cv_static_funcs.size());
    JS_SetModuleExportList(ctx, m, js_cv_constants.data(), js_cv_constants.size());
    JS_SetModuleExportList(ctx, m, js_cv_constructors.data(), js_cv_constructors.size());
  }

  /*cv_class = JS_NewObject(ctx);

  JS_SetPropertyFunctionList(ctx, cv_class, js_cv_static_funcs.data(),
  js_cv_static_funcs.size()); JS_SetPropertyFunctionList(ctx, cv_class, js_cv_constants.data(),
  js_cv_constants.size()); JS_SetModuleExport(ctx, m, "default", cv_class);*/

  /*atom = JS_NewAtom(ctx, "cv");

  if(JS_HasProperty(ctx, g, atom)) {
     cvObj = JS_GetProperty(ctx, g, atom);
   } else {
     cvObj = JS_NewObject(ctx);
 }
   JS_SetPropertyFunctionList(ctx, cvObj, js_cv_static_funcs.data(), js_cv_static_funcs.size());
   JS_SetPropertyFunctionList(ctx, cvObj, js_cv_constants.data(), js_cv_constants.size());

     if(!JS_HasProperty(ctx, g, atom)) {
       JS_SetProperty(ctx, g, atom, cvObj);
     }

   JS_SetModuleExport(ctx, m, "default", cvObj);*/

  JS_FreeValue(ctx, g);
  // JS_FreeValue(ctx, cvObj);
  return 0;
}

extern "C" void
js_cv_export(JSContext* ctx, JSModuleDef* m) {
  JS_AddModuleExport(ctx, m, "Exception");
  JS_AddModuleExport(ctx, m, "Scalar");
  JS_AddModuleExportList(ctx, m, js_cv_static_funcs.data(), js_cv_static_funcs.size());
  JS_AddModuleExportList(ctx, m, js_cv_constants.data(), js_cv_constants.size());
  JS_AddModuleExportList(ctx, m, js_cv_constructors.data(), js_cv_constructors.size());
  JS_AddModuleExport(ctx, m, "default");
}

#if defined(JS_CV_MODULE)
#define JS_INIT_MODULE VISIBLE js_init_module
#else
#define JS_INIT_MODULE js_init_module_cv
#endif

extern "C" JSModuleDef*
JS_INIT_MODULE(JSContext* ctx, const char* module_name) {
  JSModuleDef* m;

  if(!(m = JS_NewCModule(ctx, module_name, &js_cv_init)))
    return NULL;

  js_cv_export(ctx, m);
  return m;
}
