#include "js_alloc.hpp"
#include "js_mat.hpp"
#include "include/jsbindings.hpp"
#include "include/js_inputoutputarray.hpp"
#include "js_cv.hpp"
#include "include/js_criteria.hpp"
#include "util.hpp"
#include <opencv2/video/tracking.hpp>

extern "C" {
thread_local JSValue kalman_filter_proto = JS_UNDEFINED, kalman_filter_class = JS_UNDEFINED;
thread_local JSClassID js_kalman_filter_class_id;
}

extern "C" int js_kalman_filter_init(JSContext*, JSModuleDef*);

static cv::KalmanFilter*
js_kalman_filter_data2(JSContext* ctx, JSValueConst val) {
  return static_cast<cv::KalmanFilter*>(JS_GetOpaque2(ctx, val, js_kalman_filter_class_id));
}

static void
js_kalman_filter_finalizer(JSRuntime* rt, JSValue val) {
  cv::KalmanFilter* ptr = static_cast<cv::KalmanFilter*>(JS_GetOpaque(val, js_kalman_filter_class_id));

  if(ptr) {
    using T = cv::KalmanFilter;
    ptr->~T();
    js_deallocate(rt, ptr);
  }
}

/* a new object with new_target's prototype, holding a default constructed cv::KalmanFilter */
static JSValue
js_kalman_filter_new(JSContext* ctx, JSValueConst new_target) {
  JSValue proto = JS_IsUndefined(new_target) ? JS_DupValue(ctx, kalman_filter_proto) : JS_GetPropertyStr(ctx, new_target, "prototype");

  if(JS_IsException(proto))
    return JS_EXCEPTION;

  JSValue obj = JS_NewObjectProtoClass(ctx, proto, js_kalman_filter_class_id);
  JS_FreeValue(ctx, proto);

  if(JS_IsException(obj))
    return obj;

  cv::KalmanFilter* ptr = js_allocate<cv::KalmanFilter>(ctx);

  if(!ptr) {
    JS_FreeValue(ctx, obj);
    return JS_EXCEPTION;
  }

  new(ptr) cv::KalmanFilter();
  JS_SetOpaque(obj, ptr);
  return obj;
}

/* new KalmanFilter(dynamParams?, measureParams?, controlParams?, type?) */
static JSValue
js_kalman_filter_constructor(JSContext* ctx, JSValueConst new_target, int argc, JSValueConst argv[]) {
  int32_t params[4] = {0, 0, 0, CV_32F};

  for(int i = 0; i < 4 && i < argc; i++)
    if(JS_ToInt32(ctx, &params[i], argv[i]))
      return JS_EXCEPTION;

  JSValue obj = js_kalman_filter_new(ctx, new_target);

  if(JS_IsException(obj) || argc == 0)
    return obj;

  try {
    js_kalman_filter_data2(ctx, obj)->init(params[0], params[1], params[2], params[3]);
  } catch(const cv::Exception& e) {
    JS_FreeValue(ctx, obj);
    return js_cv_throw(ctx, e);
  }

  return obj;
}


enum {
  KALMAN_PREDICT = 0,
  KALMAN_CORRECT,
};

static JSValue
js_kalman_filter_method(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  cv::KalmanFilter* kf = js_kalman_filter_data2(ctx, this_val);
  cv::Mat ret;

  if(!kf)
    return JS_EXCEPTION;

  cv::Mat* arg = argc > 0 && !JS_IsUndefined(argv[0]) ? js_mat_data2(ctx, argv[0]) : nullptr;

  if(argc > 0 && !JS_IsUndefined(argv[0]) && !arg)
    return JS_EXCEPTION;

  try {
    switch(magic) {
      case KALMAN_PREDICT: ret = kf->predict(arg ? *arg : cv::Mat()); break;
      case KALMAN_CORRECT: {
        if(!arg)
          return JS_ThrowTypeError(ctx, "correct(measurement): measurement must be a Mat");

        ret = kf->correct(*arg);
        break;
      }
    }
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return js_mat_wrap(ctx, ret);
}

enum {
  KALMAN_STATEPRE,
  KALMAN_STATEPOST,
  KALMAN_TRANSITIONMATRIX,
  KALMAN_CONTROLMATRIX,
  KALMAN_MEASUREMENTMATRIX,
  KALMAN_PROCESSNOISECOV,
  KALMAN_MEASUREMENTNOISECOV,
  KALMAN_ERRORCOVPRE,
  KALMAN_GAIN,
  KALMAN_ERRORCOVPOST,
};

static cv::Mat*
js_kalman_filter_member(cv::KalmanFilter& kf, int magic) {
  switch(magic) {
    case KALMAN_STATEPRE: return &kf.statePre;
    case KALMAN_STATEPOST: return &kf.statePost;
    case KALMAN_TRANSITIONMATRIX: return &kf.transitionMatrix;
    case KALMAN_CONTROLMATRIX: return &kf.controlMatrix;
    case KALMAN_MEASUREMENTMATRIX: return &kf.measurementMatrix;
    case KALMAN_PROCESSNOISECOV: return &kf.processNoiseCov;
    case KALMAN_MEASUREMENTNOISECOV: return &kf.measurementNoiseCov;
    case KALMAN_ERRORCOVPRE: return &kf.errorCovPre;
    case KALMAN_GAIN: return &kf.gain;
    case KALMAN_ERRORCOVPOST: return &kf.errorCovPost;
  }
  return nullptr;
}

/* the returned Mat shares its data with the filter: writing into it sets the filter up */
static JSValue
js_kalman_filter_get(JSContext* ctx, JSValueConst this_val, int magic) {
  cv::KalmanFilter* kf = js_kalman_filter_data2(ctx, this_val);

  return kf ? js_mat_wrap(ctx, *js_kalman_filter_member(*kf, magic)) : JS_EXCEPTION;
}

static JSValue
js_kalman_filter_set(JSContext* ctx, JSValueConst this_val, JSValueConst value, int magic) {
  cv::KalmanFilter* kf = js_kalman_filter_data2(ctx, this_val);
  cv::Mat* mat = kf ? js_mat_data2(ctx, value) : nullptr;

  if(!mat)
    return JS_EXCEPTION;

  *js_kalman_filter_member(*kf, magic) = *mat;
  return JS_UNDEFINED;
}

/* findTransformECC(templateImage, inputImage, warpMatrix, motionType?, criteria?, inputMask?, gaussFiltSize?)
   -> correlation coefficient. An empty warpMatrix starts as the identity */
static JSValue
js_find_transform_ecc(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  if(argc < 3)
    return JS_ThrowTypeError(ctx, "findTransformECC(templateImage, inputImage, warpMatrix, motionType, criteria, inputMask, gaussFiltSize)");

  JSInputArray templ = js_cv_inputarray(ctx, argv[0]), input = js_cv_inputarray(ctx, argv[1]);
  cv::Mat* warp = js_mat_data2(ctx, argv[2]);
  int32_t motion = cv::MOTION_AFFINE, filt_size = 5;
  cv::TermCriteria criteria(cv::TermCriteria::COUNT + cv::TermCriteria::EPS, 50, 0.001);
  cv::Mat mask;
  double cc = 0;

  if(!warp)
    return JS_EXCEPTION;

  if(argc > 3 && !JS_IsUndefined(argv[3]))
    JS_ToInt32(ctx, &motion, argv[3]);
  if(argc > 4)
    criteria = js_criteria_read(ctx, argv[4], criteria);
  if(argc > 5)
    if(cv::Mat* m = js_mat_data_nothrow(argv[5]))
      mask = *m;
  if(argc > 6)
    JS_ToInt32(ctx, &filt_size, argv[6]);

  try {
    if(warp->empty())
      *warp = cv::Mat(cv::Mat::eye(motion == cv::MOTION_HOMOGRAPHY ? 3 : 2, 3, CV_32F));

    cc = cv::findTransformECC(templ, input, *warp, motion, criteria, mask, filt_size);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_NewFloat64(ctx, cc);
}

static JSClassDef js_kalman_filter_class = {
    .class_name = "KalmanFilter",
    .finalizer = js_kalman_filter_finalizer,
};

static const JSCFunctionListEntry js_kalman_filter_proto_funcs[] = {
    JS_CFUNC_MAGIC_DEF("predict", 0, js_kalman_filter_method, KALMAN_PREDICT),
    JS_CFUNC_MAGIC_DEF("correct", 1, js_kalman_filter_method, KALMAN_CORRECT),
    JS_CGETSET_MAGIC_DEF("statePre", js_kalman_filter_get, js_kalman_filter_set, KALMAN_STATEPRE),
    JS_CGETSET_MAGIC_DEF("statePost", js_kalman_filter_get, js_kalman_filter_set, KALMAN_STATEPOST),
    JS_CGETSET_MAGIC_DEF("transitionMatrix", js_kalman_filter_get, js_kalman_filter_set, KALMAN_TRANSITIONMATRIX),
    JS_CGETSET_MAGIC_DEF("controlMatrix", js_kalman_filter_get, js_kalman_filter_set, KALMAN_CONTROLMATRIX),
    JS_CGETSET_MAGIC_DEF("measurementMatrix", js_kalman_filter_get, js_kalman_filter_set, KALMAN_MEASUREMENTMATRIX),
    JS_CGETSET_MAGIC_DEF("processNoiseCov", js_kalman_filter_get, js_kalman_filter_set, KALMAN_PROCESSNOISECOV),
    JS_CGETSET_MAGIC_DEF("measurementNoiseCov", js_kalman_filter_get, js_kalman_filter_set, KALMAN_MEASUREMENTNOISECOV),
    JS_CGETSET_MAGIC_DEF("errorCovPre", js_kalman_filter_get, js_kalman_filter_set, KALMAN_ERRORCOVPRE),
    JS_CGETSET_MAGIC_DEF("gain", js_kalman_filter_get, js_kalman_filter_set, KALMAN_GAIN),
    JS_CGETSET_MAGIC_DEF("errorCovPost", js_kalman_filter_get, js_kalman_filter_set, KALMAN_ERRORCOVPOST),
    JS_DELETE_DEF,
    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "KalmanFilter", JS_PROP_CONFIGURABLE),
};

static const JSCFunctionListEntry js_video_funcs[] = {
    JS_CFUNC_DEF("findTransformECC", 3, js_find_transform_ecc),
    JS_CV_CONSTANT(MOTION_TRANSLATION),
    JS_CV_CONSTANT(MOTION_EUCLIDEAN),
    JS_CV_CONSTANT(MOTION_AFFINE),
    JS_CV_CONSTANT(MOTION_HOMOGRAPHY),
    JS_CV_CONSTANT(OPTFLOW_USE_INITIAL_FLOW),
    JS_CV_CONSTANT(OPTFLOW_LK_GET_MIN_EIGENVALS),
    JS_CV_CONSTANT(OPTFLOW_FARNEBACK_GAUSSIAN),
};

extern "C" int
js_kalman_filter_init(JSContext* ctx, JSModuleDef* m) {
  JS_NewClassID(&js_kalman_filter_class_id);
  JS_NewClass(JS_GetRuntime(ctx), js_kalman_filter_class_id, &js_kalman_filter_class);

  kalman_filter_proto = JS_NewObject(ctx);
  JS_SetPropertyFunctionList(ctx, kalman_filter_proto, js_kalman_filter_proto_funcs, countof(js_kalman_filter_proto_funcs));
  JS_SetClassProto(ctx, js_kalman_filter_class_id, kalman_filter_proto);

  kalman_filter_class = JS_NewCFunction2(ctx, js_kalman_filter_constructor, "KalmanFilter", 2, JS_CFUNC_constructor, 0);
  JS_SetConstructor(ctx, kalman_filter_class, kalman_filter_proto);

  if(m) {
    JS_SetModuleExport(ctx, m, "KalmanFilter", kalman_filter_class);
    JS_SetModuleExportList(ctx, m, js_video_funcs, countof(js_video_funcs));
  }

  return 0;
}

extern "C" void
js_kalman_filter_export(JSContext* ctx, JSModuleDef* m) {
  JS_AddModuleExport(ctx, m, "KalmanFilter");
  JS_AddModuleExportList(ctx, m, js_video_funcs, countof(js_video_funcs));
}
