/* not every OpenCV build has the stitching module (build-opencv.sh min profile) */
#if __has_include(<opencv2/stitching.hpp>)
#include "js_alloc.hpp"
#include "js_mat.hpp"
#include "include/jsbindings.hpp"
#include "include/js_inputoutputarray.hpp"
#include "js_cv.hpp"
#include "include/js_matvec.hpp"
#include <opencv2/stitching.hpp>

extern "C" {
thread_local JSValue stitcher_proto = JS_UNDEFINED, stitcher_class = JS_UNDEFINED;
thread_local JSClassID js_stitcher_class_id;
}

extern "C" int js_stitcher_init(JSContext*, JSModuleDef*);

static cv::Ptr<cv::Stitcher>*
js_stitcher_data2(JSContext* ctx, JSValueConst val) {
  return static_cast<cv::Ptr<cv::Stitcher>*>(JS_GetOpaque2(ctx, val, js_stitcher_class_id));
}

static void
js_stitcher_finalizer(JSRuntime* rt, JSValue val) {
  cv::Ptr<cv::Stitcher>* ptr = static_cast<cv::Ptr<cv::Stitcher>*>(JS_GetOpaque(val, js_stitcher_class_id));

  if(ptr) {
    using T = cv::Ptr<cv::Stitcher>;
    ptr->~T();
    js_deallocate(rt, ptr);
  }
}

/* a new object with new_target's prototype, holding a default constructed cv::Ptr<cv::Stitcher> */
static JSValue
js_stitcher_new(JSContext* ctx, JSValueConst new_target) {
  JSValue proto = JS_IsUndefined(new_target) ? JS_DupValue(ctx, stitcher_proto) : JS_GetPropertyStr(ctx, new_target, "prototype");

  if(JS_IsException(proto))
    return JS_EXCEPTION;

  JSValue obj = JS_NewObjectProtoClass(ctx, proto, js_stitcher_class_id);
  JS_FreeValue(ctx, proto);

  if(JS_IsException(obj))
    return obj;

  cv::Ptr<cv::Stitcher>* ptr = js_allocate<cv::Ptr<cv::Stitcher>>(ctx);

  if(!ptr) {
    JS_FreeValue(ctx, obj);
    return JS_EXCEPTION;
  }

  new(ptr) cv::Ptr<cv::Stitcher>();
  JS_SetOpaque(obj, ptr);
  return obj;
}

static JSValue
js_stitcher_constructor(JSContext* ctx, JSValueConst new_target, int argc, JSValueConst argv[]) {
  return JS_ThrowTypeError(ctx, "Stitcher: use cv.Stitcher.create(mode)");
}

/* Stitcher.create(mode?) */
static JSValue
js_stitcher_create(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  int32_t mode = cv::Stitcher::PANORAMA;

  if(argc > 0 && !JS_IsUndefined(argv[0]))
    JS_ToInt32(ctx, &mode, argv[0]);

  JSValue obj = js_stitcher_new(ctx, JS_UNDEFINED);

  if(JS_IsException(obj))
    return obj;

  try {
    *js_stitcher_data2(ctx, obj) = cv::Stitcher::create(cv::Stitcher::Mode(mode));
  } catch(const cv::Exception& e) {
    JS_FreeValue(ctx, obj);
    return js_cv_throw(ctx, e);
  }

  return obj;
}


/* stitch(images, pano) -> status (Stitcher_OK on success); images is a MatVector or an array of Mat */
static JSValue
js_stitcher_stitch(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  cv::Ptr<cv::Stitcher>* st = js_stitcher_data2(ctx, this_val);
  int status = 0;

  if(!st)
    return JS_EXCEPTION;

  if(argc < 2)
    return JS_ThrowTypeError(ctx, "stitch(images, pano)");

  try {
    JSMatVec images(ctx, argv[0]);
    JSOutputArray pano = js_cv_outputarray(ctx, argv[1]);

    status = (*st)->stitch(images.in(), pano);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_NewInt32(ctx, status);
}


static JSClassDef js_stitcher_class = {
    .class_name = "Stitcher",
    .finalizer = js_stitcher_finalizer,
};

static const JSCFunctionListEntry js_stitcher_proto_funcs[] = {
    JS_CFUNC_DEF("stitch", 2, js_stitcher_stitch),
    JS_DELETE_DEF,
    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "Stitcher", JS_PROP_CONFIGURABLE),
};

static const JSCFunctionListEntry js_stitcher_static_funcs[] = {
    JS_CFUNC_DEF("create", 0, js_stitcher_create),
};

#define JS_STITCHER_CONSTANT(name) JS_PROP_INT32_DEF("Stitcher_" #name, cv::Stitcher::name, JS_PROP_ENUMERABLE)

static const JSCFunctionListEntry js_stitcher_constants[] = {
    JS_STITCHER_CONSTANT(PANORAMA),
    JS_STITCHER_CONSTANT(SCANS),
    JS_STITCHER_CONSTANT(OK),
    JS_STITCHER_CONSTANT(ERR_NEED_MORE_IMGS),
    JS_STITCHER_CONSTANT(ERR_HOMOGRAPHY_EST_FAIL),
    JS_STITCHER_CONSTANT(ERR_CAMERA_PARAMS_ADJUST_FAIL),
};

extern "C" int
js_stitcher_init(JSContext* ctx, JSModuleDef* m) {
  JS_NewClassID(&js_stitcher_class_id);
  JS_NewClass(JS_GetRuntime(ctx), js_stitcher_class_id, &js_stitcher_class);

  stitcher_proto = JS_NewObject(ctx);
  JS_SetPropertyFunctionList(ctx, stitcher_proto, js_stitcher_proto_funcs, countof(js_stitcher_proto_funcs));
  JS_SetClassProto(ctx, js_stitcher_class_id, stitcher_proto);

  stitcher_class = JS_NewCFunction2(ctx, js_stitcher_constructor, "Stitcher", 0, JS_CFUNC_constructor, 0);
  JS_SetConstructor(ctx, stitcher_class, stitcher_proto);
  JS_SetPropertyFunctionList(ctx, stitcher_class, js_stitcher_static_funcs, countof(js_stitcher_static_funcs));

  if(m) {
    JS_SetModuleExport(ctx, m, "Stitcher", stitcher_class);
    JS_SetModuleExportList(ctx, m, js_stitcher_constants, countof(js_stitcher_constants));
  }

  return 0;
}

extern "C" void
js_stitcher_export(JSContext* ctx, JSModuleDef* m) {
  JS_AddModuleExport(ctx, m, "Stitcher");
  JS_AddModuleExportList(ctx, m, js_stitcher_constants, countof(js_stitcher_constants));
}
#endif /* __has_include(<opencv2/stitching.hpp>) */
