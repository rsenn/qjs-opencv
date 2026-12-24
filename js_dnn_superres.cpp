/* not every OpenCV build has the contrib dnn_superres module */
#if __has_include(<opencv2/dnn_superres.hpp>)
#include "js_alloc.hpp"
#include "js_mat.hpp"
#include "include/jsbindings.hpp"
#include "include/js_inputoutputarray.hpp"
#include "js_cv.hpp"
#include <opencv2/dnn_superres.hpp>

typedef cv::Ptr<cv::dnn_superres::DnnSuperResImpl> JSDnnSuperResData;

extern "C" {
thread_local JSValue dnn_superres_proto = JS_UNDEFINED, dnn_superres_class = JS_UNDEFINED;
thread_local JSClassID js_dnn_superres_class_id;
}

extern "C" int js_dnn_superres_init(JSContext*, JSModuleDef*);

static void
js_dnn_superres_finalizer(JSRuntime* rt, JSValue val) {
  JSDnnSuperResData* sr = static_cast<JSDnnSuperResData*>(JS_GetOpaque(val, js_dnn_superres_class_id));

  if(sr) {
    sr->~JSDnnSuperResData();
    js_deallocate(rt, sr);
  }
}

/* new dnn_superres_DnnSuperResImpl(algorithm?, scale?) */
static JSValue
js_dnn_superres_constructor(JSContext* ctx, JSValueConst new_target, int argc, JSValueConst argv[]) {
  std::string algorithm;
  int32_t scale = 1;

  if(argc > 0)
    js_value_to(ctx, argv[0], algorithm);
  if(argc > 1)
    JS_ToInt32(ctx, &scale, argv[1]);

  JSValue proto = JS_IsUndefined(new_target) ? JS_DupValue(ctx, dnn_superres_proto) : JS_GetPropertyStr(ctx, new_target, "prototype");

  if(JS_IsException(proto))
    return JS_EXCEPTION;

  JSValue obj = JS_NewObjectProtoClass(ctx, proto, js_dnn_superres_class_id);
  JS_FreeValue(ctx, proto);

  if(JS_IsException(obj))
    return obj;

  JSDnnSuperResData* sr = js_allocate<JSDnnSuperResData>(ctx);

  if(!sr) {
    JS_FreeValue(ctx, obj);
    return JS_EXCEPTION;
  }

  new(sr) JSDnnSuperResData();
  JS_SetOpaque(obj, sr);

  try {
    *sr = argc > 0 ? cv::makePtr<cv::dnn_superres::DnnSuperResImpl>(algorithm, scale) : cv::makePtr<cv::dnn_superres::DnnSuperResImpl>();
  } catch(const cv::Exception& e) {
    JS_FreeValue(ctx, obj);
    return js_cv_throw(ctx, e);
  }

  return obj;
}

enum {
  SUPERRES_READ_MODEL = 0,
  SUPERRES_SET_MODEL,
  SUPERRES_UPSAMPLE,
  SUPERRES_GET_SCALE,
  SUPERRES_GET_ALGORITHM,
  SUPERRES_SET_PREFERABLE_BACKEND,
  SUPERRES_SET_PREFERABLE_TARGET,
};

static JSValue
js_dnn_superres_method(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSDnnSuperResData* sr = static_cast<JSDnnSuperResData*>(JS_GetOpaque2(ctx, this_val, js_dnn_superres_class_id));
  std::string str;
  int32_t n = 0;

  if(!sr)
    return JS_EXCEPTION;

  try {
    switch(magic) {
      /* readModel(path) */
      case SUPERRES_READ_MODEL: {
        if(argc < 1)
          return JS_ThrowTypeError(ctx, "readModel(path)");

        js_value_to(ctx, argv[0], str);
        (*sr)->readModel(str);
        break;
      }

      /* setModel(algorithm, scale) */
      case SUPERRES_SET_MODEL: {
        if(argc < 2 || JS_ToInt32(ctx, &n, argv[1]))
          return JS_ThrowTypeError(ctx, "setModel(algorithm, scale)");

        js_value_to(ctx, argv[0], str);
        (*sr)->setModel(str, n);
        break;
      }

      /* upsample(img, result) */
      case SUPERRES_UPSAMPLE: {
        if(argc < 2)
          return JS_ThrowTypeError(ctx, "upsample(img, result)");

        JSInputArray src = js_cv_inputarray(ctx, argv[0]);
        JSOutputArray dst = js_cv_outputarray(ctx, argv[1]);

        (*sr)->upsample(src, dst);
        break;
      }

      case SUPERRES_GET_SCALE: return JS_NewInt32(ctx, (*sr)->getScale());

      case SUPERRES_GET_ALGORITHM: {
        str = (*sr)->getAlgorithm();
        return JS_NewStringLen(ctx, str.data(), str.size());
      }

      case SUPERRES_SET_PREFERABLE_BACKEND:
      case SUPERRES_SET_PREFERABLE_TARGET: {
        if(argc < 1 || JS_ToInt32(ctx, &n, argv[0]))
          return JS_ThrowTypeError(ctx, "expecting a backend/target id");

        if(magic == SUPERRES_SET_PREFERABLE_BACKEND)
          (*sr)->setPreferableBackend(n);
        else
          (*sr)->setPreferableTarget(n);
        break;
      }
    }
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

static JSClassDef js_dnn_superres_class = {
    .class_name = "dnn_superres_DnnSuperResImpl",
    .finalizer = js_dnn_superres_finalizer,
};

static const JSCFunctionListEntry js_dnn_superres_proto_funcs[] = {
    JS_CFUNC_MAGIC_DEF("readModel", 1, js_dnn_superres_method, SUPERRES_READ_MODEL),
    JS_CFUNC_MAGIC_DEF("setModel", 2, js_dnn_superres_method, SUPERRES_SET_MODEL),
    JS_CFUNC_MAGIC_DEF("upsample", 2, js_dnn_superres_method, SUPERRES_UPSAMPLE),
    JS_CFUNC_MAGIC_DEF("getScale", 0, js_dnn_superres_method, SUPERRES_GET_SCALE),
    JS_CFUNC_MAGIC_DEF("getAlgorithm", 0, js_dnn_superres_method, SUPERRES_GET_ALGORITHM),
    JS_CFUNC_MAGIC_DEF("setPreferableBackend", 1, js_dnn_superres_method, SUPERRES_SET_PREFERABLE_BACKEND),
    JS_CFUNC_MAGIC_DEF("setPreferableTarget", 1, js_dnn_superres_method, SUPERRES_SET_PREFERABLE_TARGET),
    JS_DELETE_DEF,
    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "dnn_superres_DnnSuperResImpl", JS_PROP_CONFIGURABLE),
};

extern "C" int
js_dnn_superres_init(JSContext* ctx, JSModuleDef* m) {
  JS_NewClassID(&js_dnn_superres_class_id);
  JS_NewClass(JS_GetRuntime(ctx), js_dnn_superres_class_id, &js_dnn_superres_class);

  dnn_superres_proto = JS_NewObject(ctx);
  JS_SetPropertyFunctionList(ctx, dnn_superres_proto, js_dnn_superres_proto_funcs, countof(js_dnn_superres_proto_funcs));
  JS_SetClassProto(ctx, js_dnn_superres_class_id, dnn_superres_proto);

  dnn_superres_class = JS_NewCFunction2(ctx, js_dnn_superres_constructor, "dnn_superres_DnnSuperResImpl", 0, JS_CFUNC_constructor, 0);
  JS_SetConstructor(ctx, dnn_superres_class, dnn_superres_proto);

  if(m)
    JS_SetModuleExport(ctx, m, "dnn_superres_DnnSuperResImpl", dnn_superres_class);

  return 0;
}

extern "C" void
js_dnn_superres_export(JSContext* ctx, JSModuleDef* m) {
  JS_AddModuleExport(ctx, m, "dnn_superres_DnnSuperResImpl");
}
#endif /* __has_include(<opencv2/dnn_superres.hpp>) */
