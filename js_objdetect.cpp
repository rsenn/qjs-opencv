#include "js_alloc.hpp"
#include "js_mat.hpp"
#include "include/jsbindings.hpp"
#include "include/js_inputoutputarray.hpp"
#include "js_cv.hpp"
#include "include/js_matvec.hpp"
#include "js_vector.hpp"
#include <opencv2/objdetect.hpp>

extern "C" {
thread_local JSValue qrcode_detector_proto = JS_UNDEFINED, qrcode_detector_class = JS_UNDEFINED;
thread_local JSClassID js_qrcode_detector_class_id;
}

extern "C" int js_qrcode_detector_init(JSContext*, JSModuleDef*);

static cv::QRCodeDetector*
js_qrcode_detector_data2(JSContext* ctx, JSValueConst val) {
  return static_cast<cv::QRCodeDetector*>(JS_GetOpaque2(ctx, val, js_qrcode_detector_class_id));
}

static void
js_qrcode_detector_finalizer(JSRuntime* rt, JSValue val) {
  cv::QRCodeDetector* ptr = static_cast<cv::QRCodeDetector*>(JS_GetOpaque(val, js_qrcode_detector_class_id));

  if(ptr) {
    using T = cv::QRCodeDetector;
    ptr->~T();
    js_deallocate(rt, ptr);
  }
}

/* a new object with new_target's prototype, holding a default constructed cv::QRCodeDetector */
static JSValue
js_qrcode_detector_new(JSContext* ctx, JSValueConst new_target) {
  JSValue proto = JS_IsUndefined(new_target) ? JS_DupValue(ctx, qrcode_detector_proto) : JS_GetPropertyStr(ctx, new_target, "prototype");

  if(JS_IsException(proto))
    return JS_EXCEPTION;

  JSValue obj = JS_NewObjectProtoClass(ctx, proto, js_qrcode_detector_class_id);
  JS_FreeValue(ctx, proto);

  if(JS_IsException(obj))
    return obj;

  cv::QRCodeDetector* ptr = js_allocate<cv::QRCodeDetector>(ctx);

  if(!ptr) {
    JS_FreeValue(ctx, obj);
    return JS_EXCEPTION;
  }

  new(ptr) cv::QRCodeDetector();
  JS_SetOpaque(obj, ptr);
  return obj;
}

static JSValue
js_qrcode_detector_constructor(JSContext* ctx, JSValueConst new_target, int argc, JSValueConst argv[]) {
  return js_qrcode_detector_new(ctx, new_target);
}


enum {
  QR_DETECT = 0,
  QR_DECODE,
  QR_DECODE_CURVED,
  QR_DETECT_AND_DECODE,
  QR_DETECT_AND_DECODE_CURVED,
  QR_DETECT_MULTI,
  QR_DETECT_AND_DECODE_MULTI,
  QR_DECODE_MULTI,
  QR_SET_EPS_X,
  QR_SET_EPS_Y,
};

/* a Mat passed as an optional output receives it, anything else drops it */
static cv::_OutputArray
js_qrcode_output(int argc, JSValueConst argv[], int i) {
  if(i < argc)
    if(cv::Mat* m = js_mat_data_nothrow(argv[i]))
      return cv::_OutputArray(*m);

  return cv::noArray();
}

/* store decoded strings into a StringVector or a JS array */
static bool
js_qrcode_strings(JSContext* ctx, JSValueConst out, const std::vector<std::string>& info) {
  if(JSVector<std::string>* sv = JSVector<std::string>::fromJS(out)) {
    *sv->vec = info;
    return true;
  }

  if(!JS_IsArray(ctx, out))
    return false;

  JS_SetPropertyStr(ctx, out, "length", JS_NewInt32(ctx, 0));

  for(size_t i = 0; i < info.size(); i++)
    JS_SetPropertyUint32(ctx, out, i, JS_NewStringLen(ctx, info[i].data(), info[i].size()));

  return true;
}

static JSValue
js_qrcode_detector_method(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  cv::QRCodeDetector* qr = js_qrcode_detector_data2(ctx, this_val);
  std::string text;
  bool found = false;

  if(!qr)
    return JS_EXCEPTION;

  if(argc < 1)
    return JS_ThrowTypeError(ctx, "QRCodeDetector: missing argument");

  if(magic == QR_SET_EPS_X || magic == QR_SET_EPS_Y) {
    double eps = 0;

    if(JS_ToFloat64(ctx, &eps, argv[0]))
      return JS_EXCEPTION;

    if(magic == QR_SET_EPS_X)
      qr->setEpsX(eps);
    else
      qr->setEpsY(eps);

    return JS_UNDEFINED;
  }

  try {
    JSInputArray img = js_cv_inputarray(ctx, argv[0]);

    switch(magic) {
      /* detect(img, points) -> bool */
      case QR_DETECT:
      case QR_DETECT_MULTI: {
        cv::Mat* points = argc > 1 ? js_mat_data2(ctx, argv[1]) : nullptr;

        if(!points)
          return JS_ThrowTypeError(ctx, "detect(img, points): points must be a Mat");

        found = magic == QR_DETECT ? qr->detect(img, *points) : qr->detectMulti(img, *points);
        return JS_NewBool(ctx, found);
      }

      /* decode(img, points, straightCode?) -> string */
      case QR_DECODE:
      case QR_DECODE_CURVED: {
        cv::Mat* points = argc > 1 ? js_mat_data2(ctx, argv[1]) : nullptr;

        if(!points)
          return JS_ThrowTypeError(ctx, "decode(img, points): points must be a Mat");

        text = magic == QR_DECODE ? qr->decode(img, *points, js_qrcode_output(argc, argv, 2))
                                  : qr->decodeCurved(img, *points, js_qrcode_output(argc, argv, 2));
        break;
      }

      /* detectAndDecode(img, points?, straightCode?) -> string, "" when nothing was read */
      case QR_DETECT_AND_DECODE:
      case QR_DETECT_AND_DECODE_CURVED: {
        text = magic == QR_DETECT_AND_DECODE
                   ? qr->detectAndDecode(img, js_qrcode_output(argc, argv, 1), js_qrcode_output(argc, argv, 2))
                   : qr->detectAndDecodeCurved(img, js_qrcode_output(argc, argv, 1), js_qrcode_output(argc, argv, 2));
        break;
      }

      /* detectAndDecodeMulti(img, decodedInfo, points?, straightCodes?) -> bool
         decodeMulti(img, points, decodedInfo, straightCodes?) -> bool
         decodedInfo is a StringVector or an array */
      case QR_DETECT_AND_DECODE_MULTI:
      case QR_DECODE_MULTI: {
        const bool decode_only = magic == QR_DECODE_MULTI;
        std::vector<std::string> info;
        cv::Mat* points = decode_only && argc > 1 ? js_mat_data2(ctx, argv[1]) : nullptr;
        int info_arg = decode_only ? 2 : 1;

        if(decode_only && !points)
          return JS_ThrowTypeError(ctx, "decodeMulti(img, points, decodedInfo): points must be a Mat");

        if(argc <= info_arg || !(JS_IsArray(ctx, argv[info_arg]) || JSVector<std::string>::fromJS(argv[info_arg])))
          return JS_ThrowTypeError(ctx, "decodedInfo must be a StringVector or an array");

        /* without a fourth argument the codes go into a temporary */
        JSMatVec straight(ctx, argc > 3 ? argv[3] : JS_UNDEFINED, argc > 3);
        std::vector<cv::Mat> dropped;
        cv::_OutputArray codes = argc > 3 ? straight.out() : cv::_OutputArray(dropped);

        found = decode_only ? qr->decodeMulti(img, *points, info, codes)
                            : qr->detectAndDecodeMulti(img, info, js_qrcode_output(argc, argv, 2), codes);

        js_qrcode_strings(ctx, argv[info_arg], info);
        return JS_NewBool(ctx, found);
      }
    }
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_NewStringLen(ctx, text.data(), text.size());
}


static JSClassDef js_qrcode_detector_class = {
    .class_name = "QRCodeDetector",
    .finalizer = js_qrcode_detector_finalizer,
};

static const JSCFunctionListEntry js_qrcode_detector_proto_funcs[] = {
    JS_CFUNC_MAGIC_DEF("detect", 2, js_qrcode_detector_method, QR_DETECT),
    JS_CFUNC_MAGIC_DEF("decode", 2, js_qrcode_detector_method, QR_DECODE),
    JS_CFUNC_MAGIC_DEF("decodeCurved", 2, js_qrcode_detector_method, QR_DECODE_CURVED),
    JS_CFUNC_MAGIC_DEF("detectAndDecode", 1, js_qrcode_detector_method, QR_DETECT_AND_DECODE),
    JS_CFUNC_MAGIC_DEF("detectAndDecodeCurved", 1, js_qrcode_detector_method, QR_DETECT_AND_DECODE_CURVED),
    JS_CFUNC_MAGIC_DEF("detectMulti", 2, js_qrcode_detector_method, QR_DETECT_MULTI),
    JS_CFUNC_MAGIC_DEF("detectAndDecodeMulti", 2, js_qrcode_detector_method, QR_DETECT_AND_DECODE_MULTI),
    JS_CFUNC_MAGIC_DEF("decodeMulti", 3, js_qrcode_detector_method, QR_DECODE_MULTI),
    JS_CFUNC_MAGIC_DEF("setEpsX", 1, js_qrcode_detector_method, QR_SET_EPS_X),
    JS_CFUNC_MAGIC_DEF("setEpsY", 1, js_qrcode_detector_method, QR_SET_EPS_Y),
    JS_DELETE_DEF,
    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "QRCodeDetector", JS_PROP_CONFIGURABLE),
};

extern "C" int
js_qrcode_detector_init(JSContext* ctx, JSModuleDef* m) {
  JS_NewClassID(&js_qrcode_detector_class_id);
  JS_NewClass(JS_GetRuntime(ctx), js_qrcode_detector_class_id, &js_qrcode_detector_class);

  qrcode_detector_proto = JS_NewObject(ctx);
  JS_SetPropertyFunctionList(ctx, qrcode_detector_proto, js_qrcode_detector_proto_funcs, countof(js_qrcode_detector_proto_funcs));
  JS_SetClassProto(ctx, js_qrcode_detector_class_id, qrcode_detector_proto);

  qrcode_detector_class = JS_NewCFunction2(ctx, js_qrcode_detector_constructor, "QRCodeDetector", 0, JS_CFUNC_constructor, 0);
  JS_SetConstructor(ctx, qrcode_detector_class, qrcode_detector_proto);

  if(m) {
    JS_SetModuleExport(ctx, m, "QRCodeDetector", qrcode_detector_class);
  }

  return 0;
}

extern "C" void
js_qrcode_detector_export(JSContext* ctx, JSModuleDef* m) {
  JS_AddModuleExport(ctx, m, "QRCodeDetector");
}
