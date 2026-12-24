#ifndef JS_CRITERIA_HPP
#define JS_CRITERIA_HPP

#include <quickjs.h>
#include <opencv2/core.hpp>

/* termination criteria {type, maxCount, epsilon} object or [type, maxCount, epsilon] array */
static inline cv::TermCriteria
js_criteria_read(JSContext* ctx, JSValueConst value, const cv::TermCriteria& dflt) {
  cv::TermCriteria tc = dflt;
  JSValue t, c, e;
  int32_t type;
  double eps;

  if(!JS_IsObject(value))
    return tc;

  if(JS_IsArray(ctx, value)) {
    t = JS_GetPropertyUint32(ctx, value, 0);
    c = JS_GetPropertyUint32(ctx, value, 1);
    e = JS_GetPropertyUint32(ctx, value, 2);
  } else {
    t = JS_GetPropertyStr(ctx, value, "type");
    c = JS_GetPropertyStr(ctx, value, "maxCount");
    e = JS_GetPropertyStr(ctx, value, "epsilon");
  }

  if(!JS_IsUndefined(t) && !JS_ToInt32(ctx, &type, t))
    tc.type = type;
  if(!JS_IsUndefined(c) && !JS_ToInt32(ctx, &type, c))
    tc.maxCount = type;
  if(!JS_IsUndefined(e) && !JS_ToFloat64(ctx, &eps, e))
    tc.epsilon = eps;

  JS_FreeValue(ctx, t);
  JS_FreeValue(ctx, c);
  JS_FreeValue(ctx, e);
  return tc;
}

#endif /* defined(JS_CRITERIA_HPP) */
