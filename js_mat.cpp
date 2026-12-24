
#include "js_mat.hpp"
#include "cutils.h"
#include "js_cv.hpp"
#include "js_alloc.hpp"
#include "include/js_array.hpp"
#include "js_point.hpp"
#include "js_rect.hpp"
#include "js_size.hpp"
#include "js_typed_array.hpp"
#include "js_umat.hpp"
#include "include/jsbindings.hpp"
#include "include/js_inputoutputarray.hpp"
#include <quickjs.h>
#include <opencv2/core/cvdef.h>
#include <opencv2/core/hal/interface.h>
#include <sys/types.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <list>
#include <new>

#include <opencv2/imgproc.hpp>
#ifdef HAVE_OPENCV2_GEOMETRY_HPP
#include <opencv2/geometry.hpp>
#endif
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include <cassert>
#include "include/util.hpp"

enum {
  PROP_COLS = 0,
  PROP_ROWS,
  PROP_DIMS,
  PROP_MATSIZE,
  PROP_SUBMATRIX,
  PROP_STEP,
};
enum {
  METHOD_CREATE = 0,
  METHOD_COL,
  METHOD_ROW,
  METHOD_COL_RANGE,
  METHOD_ROW_RANGE,
  METHOD_CLONE,
  METHOD_ROI,
  METHOD_RELEASE,
  METHOD_DELETE,
  METHOD_DUP,
  METHOD_CLEAR,
  METHOD_RESET,
  METHOD_RESIZE,
  METHOD_STEP1,
  METHOD_LOCATE_ROI,
  METHOD_PTR,
  METHOD_TOTAL,
  METHOD_INV,
  METHOD_CHANNELS,
  METHOD_TYPE,
  METHOD_DEPTH,
  METHOD_SIZE,
  METHOD_ELEMSIZE,
  METHOD_ELEMSIZE1,
  METHOD_DIAG,
  METHOD_EMPTY,
  METHOD_CONTINUOUS,
};
enum {
  MAT_EXPR_AND = 0,
  MAT_EXPR_OR,
  MAT_EXPR_XOR,
  MAT_EXPR_MUL,
  MAT_EXPR_DIV,
  MAT_EXPR_SHL,
  MAT_EXPR_SHR,
  MAT_EXPR_ADD,
  MAT_EXPR_SUB,
};
enum { MAT_ITERATOR_KEYS, MAT_ITERATOR_VALUES, MAT_ITERATOR_ENTRIES };
enum {
  MAT_TYPED_AT_CHAR = 0,
  MAT_TYPED_AT_UCHAR,
  MAT_TYPED_AT_SHORT,
  MAT_TYPED_AT_USHORT,
  MAT_TYPED_AT_INT,
  MAT_TYPED_AT_FLOAT,
  MAT_TYPED_AT_DOUBLE,
  MAT_TYPED_PTR_CHAR,
  MAT_TYPED_PTR_UCHAR,
  MAT_TYPED_PTR_SHORT,
  MAT_TYPED_PTR_USHORT,
  MAT_TYPED_PTR_INT,
  MAT_TYPED_PTR_FLOAT,
  MAT_TYPED_PTR_DOUBLE,
};
extern "C" {
thread_local JSValue mat_proto = JS_UNDEFINED, mat_class = JS_UNDEFINED, mat_iterator_proto = JS_UNDEFINED, mat_iterator_class = JS_UNDEFINED;
thread_local JSClassID js_mat_class_id = 0, js_mat_iterator_class_id = 0;

thread_local JSValue umat_proto = JS_UNDEFINED, umat_class = JS_UNDEFINED;
thread_local JSClassID js_umat_class_id = 0;

static void
js_mat_free_func(JSRuntime* rt, void* opaque, void* ptr) {
  JSMatData* mat = static_cast<JSMatData*>(opaque);

  mat->release();
  js_free_rt(rt, mat);
}
}

thread_local std::vector<JSMatData*> mat_list;
thread_local std::list<JSMatData*> mat_freed;

static inline std::vector<int>
js_mat_sizes(const JSMatData& mat) {
  const cv::MatSize size(mat.size);
  std::vector<int> sizes;

  if(mat.dims == 2) {
    sizes.push_back(mat.rows);
    sizes.push_back(mat.cols);
  } else if(mat.dims > 0)
    std::copy(&size[0], &size[mat.dims], std::back_inserter(sizes));

  return sizes;
}

static inline std::vector<std::string>
js_mat_dimensions(const JSMatData& mat) {
  std::vector<int> sizes = js_mat_sizes(mat);
  std::vector<std::string> dimensions;

  std::transform(sizes.cbegin(), sizes.cend(), std::back_inserter(dimensions), static_cast<std::string (*)(int)>(&std::to_string));
  return dimensions;
}

static inline JSMatData*
js_mat_track(JSContext* ctx, JSMatData* s) {
  std::vector<cv::Mat*> deallocate;

  for(;;) {
    auto it2 = std::find(mat_freed.cbegin(), mat_freed.cend(), s);
    if(it2 != mat_freed.cend()) {
      deallocate.push_back(s);

      // std::cerr << "allocated @" << static_cast<void*>(s) << " which is in free list" <<
      // std::endl;

      // mat_freed.erase(it2);
      s = js_allocate<cv::Mat>(ctx);
      memcpy(s, deallocate[deallocate.size() - 1], sizeof(JSMatData));

    } else {
      break;
    }
  }

  mat_list.push_back(s);

  for(const auto& ptr : deallocate)
    js_deallocate(ctx, ptr);
  return s;
}

JSValue
js_mat_new(JSContext* ctx, uint32_t rows, uint32_t cols, int type) {
  JSValue ret;
  JSMatData* s;
  if(JS_IsUndefined(mat_proto))
    js_mat_init(ctx, NULL);
  ret = JS_NewObjectProtoClass(ctx, mat_proto, js_mat_class_id);
  s = js_mat_track(ctx, js_allocate<cv::Mat>(ctx));
  if(cols || rows || type) {
    new(s) cv::Mat(rows, cols, type);
  } else {
    new(s) cv::Mat();
  }
#ifdef DEBUG_MAT
  std::cerr << ((cols > 0 || rows > 0) ? "js_mat_new (h,w)" : "js_mat_new      ");
  js_mat_dump(s);
  std::cerr << std::endl;
#endif
  JS_SetOpaque(ret, s);
  return ret;
}

JSValue
js_mat_wrap(JSContext* ctx, const cv::Mat& mat) {
  JSValue ret;
  JSMatData* s;
  ret = JS_NewObjectProtoClass(ctx, mat_proto, js_mat_class_id);

  s = js_mat_track(ctx, js_allocate<cv::Mat>(ctx));
  new(s) cv::Mat();
  *s = mat;
#ifdef DEBUG_MAT
  std::cerr << "js_mat_wrap     ";
  auto posList = std::find(mat_list.cbegin(), mat_list.cend(), const_cast<JSMatData*>(&mat));
  bool inList;
  if((inList = posList != mat_list.cend())) {
    std::cerr << "arg[" << (posList - mat_list.cbegin()) << "]=" << static_cast<const void*>(&mat);
    std::cerr << ", inList(arg)=" << (inList ? "true" : "false");
  } else {
    std::cerr << "arg=" << static_cast<const void*>(&mat);
  }
  js_mat_dump(s);
  std::cerr << std::endl;
#endif

  JS_SetOpaque(ret, s);
  return ret;
}

#ifdef DEBUG_MAT
static inline std::map<void*, std::vector<JSMatData*>>
js_mat_data(void* data = nullptr) {
  std::map<void*, std::vector<JSMatData*>> ret;
  for(auto mat : mat_list) {
    const auto u = mat->u;
    if(u != nullptr && (data == nullptr || u == data)) {
      void* data = u;
      if(ret.find(data) == ret.end()) {
        std::vector<JSMatData*> v{mat};
        ret.insert({data, v});
      } else {
        ret[data].push_back(mat);
      }
    }
  }

  return ret;
}

static inline void
js_mat_print_data(const std::map<void*, std::vector<JSMatData*>>& data, size_t minSize = 1) {

  for(const auto& [key, value] : data) {

    if(value.size() >= minSize) {
      std::cerr << "data @" << key << " =";

      for(const auto& ptr : value) {
        size_t refcount = ptr->u ? ptr->u->refcount : 0;
        std::cerr << " mat @" << static_cast<void*>(ptr);
        if(refcount > 1)
          std::cerr << " (refcount=" << refcount << ")";
      }
      std::cerr << std::endl;
    }
  }
}

static inline void
js_mat_dump(JSMatData* const s) {
  auto posList = std::find(mat_list.cbegin(), mat_list.cend(), s);
  bool inList = posList != mat_list.cend();
  bool inFreed = std::find(mat_freed.cbegin(), mat_freed.cend(), s) != mat_freed.cend();
  const auto u = s->u;
  std::cerr << " mat" << "[" << (posList - mat_list.cbegin()) << "]=" << static_cast<void*>(s);

  if(inList)
    std::cerr << ", inList=" << (inList ? "true" : "false");
  if(inFreed)
    std::cerr << ", inFreed=" << (inFreed ? "true" : "false");

  if(s->rows || s->cols || s->channels() > 1 || s->depth() > 0) {
    std::cerr << ", rows=" << s->rows;
    std::cerr << ", cols=" << s->cols;
    std::cerr << ", channels=" << s->channels();
    std::cerr << ", depth=" << s->depth();
  }

  if(u != nullptr) {

    // if(u->refcount)
    std::cerr << ", refcount=" << u->refcount;
    if(u->data)
      std::cerr << ", data=" << static_cast<void*>(u->data);
    if(u->size)
      std::cerr << ", size=" << u->size;
  }
}
#endif

static std::pair<JSSizeData<uint32_t>, int>
js_mat_params(JSContext* ctx, int& index, int argc, JSValueConst argv[]) {
  JSSizeData<uint32_t> size;
  int32_t type = 0;
  if(index < argc) {
    if(js_size_read(ctx, argv[index], &size)) {
      index++;
    } else if(index + 1 < argc && !JS_ToUint32(ctx, &size.height, argv[0]) && !JS_ToUint32(ctx, &size.width, argv[1])) {
      index += 2;
    }
    if(index < argc)
      if(!JS_ToInt32(ctx, &type, argv[index]))
        index++;
  }

  return std::make_pair(size, type);
}

static std::pair<std::vector<int>, int>
js_mat_params2(JSContext* ctx, int& index, int argc, JSValueConst argv[]) {
  JSSizeData<uint32_t> size;
  std::vector<int> sizes;
  int32_t type = 0;

  if(index < argc) {
    if(js_is_array(ctx, argv[index])) {
      js_array_to(ctx, argv[index], sizes);
      ++index;
    } else if(js_size_read(ctx, argv[index], &size)) {
      sizes.push_back(size.height);
      sizes.push_back(size.width);
      ++index;
    } else if(index + 1 < argc) {
      uint32_t rows, cols;

      if(!JS_ToUint32(ctx, &rows, argv[index]) && !JS_ToUint32(ctx, &cols, argv[index + 1])) {
        sizes.push_back(rows);
        sizes.push_back(cols);
        index += 2;
      }
    }

    if(index < argc)
      if(!JS_ToInt32(ctx, &type, argv[index]))
        index++;
  }

  return std::make_pair(sizes, type);
}

static BOOL
js_mat_initialize(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSMatData* m = js_mat_data(this_val);

  if(argc == 0) {
    new(m) cv::Mat();
  } else {
    int32_t type = 0;
    int index = 0;
    bool haveType = false;
    uint8_t* buf = 0;
    JSSizeData<double>* size;
    std::vector<int> sizes;
    std::vector<size_t> steps;
    cv::Scalar scalar = {0, 0, 0, 0};
    JSValue abuf = JS_NULL;
    JSMatData* other;

    if((other = js_mat_data(argv[0]))) {
      /* opencv.js's `new cv.Mat(other)` creates a shallow-copy handle -
       * cv::Mat's copy constructor shares the reference-counted buffer,
       * matching that semantics (see the `.dup()` method, which does the
       * same thing but into a freshly-wrapped object instead of `this`). */
      new(m) cv::Mat(*other);
      return TRUE;
    }

    JSInputArray array = js_vector_inputarray(argv[0]);

    if(!js_is_noarray(array) && array.isVector()) {
      new(m) cv::Mat(array.size(), array.type());

      array.getMat().copyTo(*m);
      return TRUE;

    } else if(argc >= 3 && JS_IsNumber(argv[0]) && js_is_array(ctx, argv[1])) {
      /* `new Mat(ndims, sizes, type)`. `ndims` itself isn't used beyond
       * this - dimensionality is implied by sizes.size(). Must write into
       * the outer `type` (not a locally-shadowed one, which silently
       * discarded the parsed value) and advance `index` past all three
       * consumed arguments - otherwise the generic tail below reinterprets
       * argv[0] (ndims) as the type and argv[1] (the sizes array) as a
       * Scalar, producing a Mat with a nonsensical type/fill value. */
      int32_t ndims;
      js_value_to(ctx, argv[0], ndims);
      js_array_to(ctx, argv[1], sizes);
      js_value_to(ctx, argv[2], type);
      index = 3;
      haveType = true;

    } else if(js_is_typedarray(ctx, argv[0])) {
      /* `new Mat(typedArray)` with no explicit shape is rejected rather than
       * inferring sizes = [length]: that silently built a genuinely 1D Mat
       * while .rows/.cols reported a misleading "1 x length" 2D shape (see
       * BUGS: mat-from-flat-typedarray-at-2arg-wrong). opencv.js has no
       * equivalent bare-array overload either - cv.matFromArray(rows, cols,
       * type, array) always requires the shape up front. Callers must do
       * the same here via the existing ArrayBuffer-consuming path. */
      JS_ThrowTypeError(ctx,
                        "new Mat(typedArray) requires an explicit shape - use "
                        "new Mat(rows, cols, type, typedArray.buffer) or "
                        "new Mat(sizes, type, typedArray.buffer) instead");
      return FALSE;
    } else if(js_is_array(ctx, argv[0])) {
      if(js_array_to(ctx, argv[0], sizes) <= 0) {
        JS_ThrowTypeError(ctx, "argument %d must be an Array that contains 1 or more sizes", index + 1);
        return FALSE;
      }
      ++index;
    } else if((size = js_size_data(argv[0]))) {
      sizes.push_back(size->height);
      sizes.push_back(size->width);
      ++index;
    } else if(argc > 1 && JS_IsNumber(argv[0]) && JS_IsNumber(argv[1])) {
      uint32_t rows, cols;
      JS_ToUint32(ctx, &rows, argv[0]);
      JS_ToUint32(ctx, &cols, argv[1]);
      sizes.push_back(rows);
      sizes.push_back(cols);
      index += 2;
    } else {
      JS_ThrowTypeError(ctx, "argument %d must be one of: Array, cv.Size, Contour, Number, TypedArray", index + 1);
      return FALSE;
    }

    if(!buf && !haveType) {
      if(index == argc || JS_ToInt32(ctx, &type, argv[index])) {
        JS_ThrowTypeError(ctx, "argument %d must be a numeric type", index + 1);
        return FALSE;
      }

      if(++index < argc) {
        if(js_is_arraybuffer(ctx, argv[index]) || js_object_is(ctx, argv[index], "[object SharedArrayBuffer]")) {
          size_t len;

          if(!(buf = JS_GetArrayBuffer(ctx, &len, argv[index]))) {
            JS_ThrowTypeError(ctx, "argument %d must be an ArrayBuffer", index + 1);
            return FALSE;
          }

          abuf = JS_DupValue(ctx, argv[index]);

          if(++index < argc) {
            if(js_is_array(ctx, argv[index])) {
              js_array_to(ctx, argv[index], steps);
            } else {
              uint32_t step;
              JS_ToUint32(ctx, &step, argv[index]);
              steps.push_back(step);
            }
            assert(steps.size() + 1 >= sizes.size());
            ++index;
          }
        } else {
          js_array_to(ctx, argv[index], scalar);
        }
      }
    }

    if(buf) {
      new(m) cv::Mat(sizes, type, buf, steps.size() ? steps.data() : nullptr);

      JSAtom prop = JS_NewAtom(ctx, "buffer");
      JS_DeleteProperty(ctx, this_val, prop, 0);
      JS_DefinePropertyValue(ctx, this_val, prop, abuf, JS_PROP_CONFIGURABLE);
      JS_FreeAtom(ctx, prop);
    } else {
      new(m) cv::Mat(sizes, type, scalar);
    }
  }

  return TRUE;
}

static JSValue
js_mat_constructor(JSContext* ctx, JSValueConst new_target, int argc, JSValueConst argv[]) {
  JSValue proto, obj = JS_UNDEFINED;
  JSMatData* m;

  if(!(m = js_mat_track(ctx, js_allocate<cv::Mat>(ctx))))
    return JS_EXCEPTION;

  /* using new_target to get the prototype is necessary when the class is extended. */
  proto = JS_GetPropertyStr(ctx, new_target, "prototype");
  if(JS_IsException(proto))
    goto fail;
  obj = JS_NewObjectProtoClass(ctx, proto, js_mat_class_id);
  JS_FreeValue(ctx, proto);

  if(JS_IsException(obj))
    goto fail;

  JS_SetOpaque(obj, m);

  if(!js_mat_initialize(ctx, obj, argc, argv))
    goto fail2;

  return obj;

fail:
  js_deallocate(ctx, m);
fail2:
  JS_FreeValue(ctx, obj);
  return JS_EXCEPTION;
}

static JSValue js_mat_buffer(JSContext* ctx, JSValueConst this_val);
static JSValue js_mat_size_value(JSContext* ctx, cv::Mat* m);

static JSValue
js_mat_funcs(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSValue ret = JS_UNDEFINED;
  int64_t i = 0, i2 = -1;
  JSPointData<double> pt;
  JSMatData* m = js_mat_data2(ctx, this_val);

  if(argc > 0) {
    JS_ToInt64(ctx, &i, argv[0]);
    pt = js_point_get(ctx, argv[0]);

    if(argc > 1)
      JS_ToInt64(ctx, &i2, argv[1]);
  }

  try {
    switch(magic) {
      case METHOD_CREATE: {
        m->~JSMatData();

        if(!js_mat_initialize(ctx, this_val, argc, argv))
          ret = JS_EXCEPTION;

        break;
      }
      case METHOD_TOTAL: {
        if(argc == 0) {
          ret = JS_NewInt64(ctx, m->total());
        } else {
          int32_t start, end = INT_MAX;

          JS_ToInt32(ctx, &start, argv[0]);

          if(argc > 1)
            JS_ToInt32(ctx, &end, argv[1]);

          ret = JS_NewInt64(ctx, m->total(start, end));
        }
        break;
      }

      case METHOD_COL: {
        ret = js_mat_wrap(ctx, m->col(i));
        break;
      }

      case METHOD_ROW: {
        ret = js_mat_wrap(ctx, m->row(i));
        break;
      }

      case METHOD_COL_RANGE: {
        int x1 = mat_col(*m, i), x2 = i2 == -1 ? m->cols : mat_col(*m, i2);
        ret = js_mat_wrap(ctx, m->colRange(x1, x2));
        break;
      }

      case METHOD_ROW_RANGE: {
        int y1 = mat_row(*m, i), y2 = i2 == -1 ? m->rows : mat_row(*m, i2);
        ret = js_mat_wrap(ctx, m->rowRange(y1, y2));
        break;
      }

      case METHOD_CLONE: {
        ret = js_mat_wrap(ctx, m->clone());
        break;
      }

      case METHOD_ROI: {
        JSRectData<double> rect = {0, 0, 0, 0};

        if(argc > 0)
          rect = js_rect_get(ctx, argv[0]);

        ret = js_mat_wrap(ctx, (*m)(rect));
        break;
      }

      case METHOD_RELEASE:
      /* opencv.js has no GC: every Mat must be freed with .delete(). Here
       * finalizers do that, so .delete() is an alias for release() - it
       * frees the pixel data eagerly and leaves a valid (empty) Mat behind,
       * which lets pasted-in opencv.js snippets run unmodified. */
      case METHOD_DELETE: {
        m->release();
        break;
      }

      case METHOD_DUP: {
        ret = js_mat_wrap(ctx, *m);
        break;
      }

      case METHOD_CLEAR: {
        *m = cv::Mat::zeros(m->rows, m->cols, m->type());
        break;
      }

      case METHOD_RESET: {
        *m = cv::Mat();
        break;
      }

      case METHOD_RESIZE: {
        uint32_t rows = 0;
        cv::Scalar color{0, 0, 0, 0};

        JS_ToUint32(ctx, &rows, argv[0]);
        if(argc > 1) {
          js_color_read(ctx, argv[1], &color);
          m->resize(rows, color);
        } else {
          m->resize(rows);
        }
        break;
      }

      case METHOD_STEP1: {
        int32_t i = 0;

        JS_ToInt32(ctx, &i, argv[0]);
        ret = JS_NewInt64(ctx, m->step1(i));
        break;
      }

      case METHOD_LOCATE_ROI: {
        cv::Size wholeSize;
        cv::Point ofs;
        m->locateROI(wholeSize, ofs);

        if(argc > 0)
          js_size_write(ctx, argv[0], wholeSize);

        if(argc > 1)
          js_point_write(ctx, argv[1], ofs);
        break;
      }

      case METHOD_PTR: {
        // Like OpenCV.js: .ptr(...coords) returns a TypedArray (element type
        // matching the Mat's depth) at the given position. Coordinates may be
        // a strict prefix of the Mat's dimensions, in which case the array
        // spans the whole remaining row/slice instead of a single element.
        if(argc > m->dims)
          return JS_ThrowRangeError(ctx, "expected at most %d coordinate(s), got %d", m->dims, argc);

        uchar* ptr = m->data;

        for(int i = 0; i < argc; i++) {
          int32_t idx = 0;

          if(JS_ToInt32(ctx, &idx, argv[i]))
            return JS_EXCEPTION;

          if(idx < 0 || idx >= m->size[i])
            return JS_ThrowRangeError(ctx, "coordinate %d (%d) out of range [0,%d)", i, idx, m->size[i]);

          ptr += size_t(idx) * m->step[i];
        }

        const size_t span = (argc == 0) ? (m->total() * size_t(m->channels())) : size_t(m->step1(argc - 1));

        TypedArrayType type(*m);
        JSValue buffer = js_mat_buffer(ctx, this_val);

        ret = js_typedarray_new(ctx, buffer, uint32_t(ptr - m->data), uint32_t(span), type);
        break;
      }

      case METHOD_INV: {
        int32_t method = cv::DECOMP_LU;

        if(argc > 0)
          method = js_value_to<int32_t>(ctx, argv[0]);

        cv::Mat inverse = m->inv(method);

        ret = js_mat_wrap(ctx, inverse);
        break;
      }

      case METHOD_CHANNELS: {
        ret = JS_NewUint32(ctx, m->channels());
        break;
      }

      case METHOD_TYPE: {
        ret = JS_NewUint32(ctx, m->type());
        break;
      }

      case METHOD_DEPTH: {
        ret = JS_NewUint32(ctx, m->depth());
        break;
      }

      case METHOD_SIZE: {
        ret = js_mat_size_value(ctx, m);
        break;
      }

      case METHOD_ELEMSIZE: {
        ret = JS_NewUint32(ctx, m->elemSize());
        break;
      }

      case METHOD_ELEMSIZE1: {
        ret = JS_NewUint32(ctx, m->elemSize1());
        break;
      }

      case METHOD_DIAG: {
        int d = 0;
        if(argc > 0)
          JS_ToInt32(ctx, &d, argv[0]);
        ret = js_mat_wrap(ctx, m->diag(d));
        break;
      }

      case METHOD_EMPTY: {
        ret = JS_NewBool(ctx, m->empty());
        break;
      }

      case METHOD_CONTINUOUS: {
        ret = JS_NewBool(ctx, m->isContinuous());
        break;
      }
    }
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return ret;
}

static JSValue
js_mat_expr(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSValue ret = JS_UNDEFINED;
  double value = 0;
  JSMatData *input, *output = nullptr, *other = nullptr;
  double scale = 1.0;
  std::array<double, 4> arr;
  BOOL scalar = FALSE;

  if((input = js_mat_data2(ctx, this_val)) == nullptr)
    return JS_EXCEPTION;

  if(argc < 1)
    return JS_EXCEPTION;

  if(JS_IsNumber(argv[0])) {
    JS_ToFloat64(ctx, &value, argv[0]);
  } else if((other = js_mat_data_nothrow(argv[0])) == nullptr) {
    js_array_to(ctx, argv[0], arr);
    scalar = TRUE;
    // js_color_read(ctx, argv[0], &color);
  }

  if(magic == 3 && argc > 1) {
    JS_ToFloat64(ctx, &scale, argv[1]);
    argv++;
    argc--;
  }

  if(argc > 1)
    output = js_mat_data2(ctx, argv[1]);

  /*if(output == nullptr)
  output = input;*/

  cv::MatExpr expr;

  cv::Mat const& mat = *input;
  cv::Mat tmp(mat.rows, mat.cols, mat.type());

  if(other == nullptr) {
    if(!scalar) {
      mat.copyTo(tmp);

      if(mat.depth() == 0) {
        switch(magic) {
          case MAT_EXPR_AND: tmp &= (uchar)value; break;
          case MAT_EXPR_OR: cv::bitwise_or(mat, cv::Scalar(value, value, value, value), tmp); break;
          case MAT_EXPR_XOR: tmp ^= (uchar)value; break;
          case MAT_EXPR_ADD: tmp = mat + value; break;
          case MAT_EXPR_SUB: tmp = mat - value; break;
          case MAT_EXPR_MUL: tmp = mat * value; break;
          case MAT_EXPR_DIV: tmp = mat / value; break;
        }
      } else {
        switch(magic) {
          case MAT_EXPR_AND: tmp &= value; break;
          case MAT_EXPR_OR: cv::bitwise_or(mat, cv::Scalar(value, value, value, value), tmp); break;
          case MAT_EXPR_XOR: tmp ^= value; break;
          case MAT_EXPR_ADD: tmp += value; break;
          case MAT_EXPR_SUB: tmp -= value; break;
          case MAT_EXPR_MUL: tmp *= value; break;
          case MAT_EXPR_DIV: tmp /= value; break;
        }
      }
    } else {
      auto& scalar = *reinterpret_cast<cv::Scalar*>(&arr);

      switch(magic) {
        case MAT_EXPR_AND: expr = mat & scalar; break;
        case MAT_EXPR_OR: expr = mat | scalar; break;
        case MAT_EXPR_XOR: expr = mat ^ scalar; break;
        case MAT_EXPR_ADD: expr = mat + scalar; break;
        case MAT_EXPR_SUB: expr = mat - scalar; break;
        case MAT_EXPR_MUL: expr = mat.mul(scalar, scale); break;
        case MAT_EXPR_DIV: expr = mat / scalar; break;
      }

      tmp = expr;
    }

    if(output)
      *output = tmp;
    else
      ret = js_mat_wrap(ctx, tmp);
  } else {

    if(input->rows != other->rows || input->cols != other->cols) {
      ret = JS_ThrowInternalError(ctx, "Mat dimensions mismatch");
    } else if(input->type() != other->type()) {
      ret = JS_ThrowInternalError(ctx, "Mat type mismatch");
    } else if(input->channels() != other->channels()) {
      ret = JS_ThrowInternalError(ctx, "Mat channels mismatch");
    } else {

      if(output == nullptr) {
        switch(magic) {
          case MAT_EXPR_AND: mat &= (*other); break;
          case MAT_EXPR_OR: mat |= (*other); break;
          case MAT_EXPR_XOR: mat ^= (*other); break;
          case MAT_EXPR_ADD: mat += (*other); break;
          case MAT_EXPR_SUB: mat -= (*other); break;
          /* mat.mul() (elementwise, matching opencv.js's Mat.mul()) needs a
           * real assignment (Mat::operator=), which needs a non-const `this`
           * - `mat` is deliberately `const Mat&` above so the other cases
           * here can use the free-function compound-assign operators
           * in-place without it, so this one case writes through `input`
           * instead. `mat *= (*other)` would silently do a real matrix
           * multiplication instead (cv::Mat::operator*=) - see BUGS:
           * mat-mul-does-matrix-multiplication-not-elementwise. */
          case MAT_EXPR_MUL: *input = mat.mul(*other, scale); break;
          case MAT_EXPR_DIV: mat /= (*other); break;
        }
      } else {
        switch(magic) {
          case MAT_EXPR_AND: (*output) = mat & (*other); break;
          case MAT_EXPR_OR: (*output) = mat | (*other); break;
          case MAT_EXPR_XOR: (*output) = mat ^ (*other); break;
          case MAT_EXPR_ADD: (*output) = mat + (*other); break;
          case MAT_EXPR_SUB: (*output) = mat - (*other); break;
          case MAT_EXPR_MUL: (*output) = mat.mul(*other, scale); break;
          case MAT_EXPR_DIV: (*output) = mat / (*other); break;
        }
      }
    }
  }

  return ret;
}

static JSValue
js_mat_init(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSValue ret = JS_UNDEFINED;
  JSMatData* m;
  int index = 0;
  auto [size, type] = js_mat_params(ctx, index, argc, argv);

  if((m = js_mat_data2(ctx, this_val))) {
    if(size.width == 0 || size.height == 0) {
      if(m->rows && m->cols) {
        size.width = m->cols;
        size.height = m->rows;
        type = m->type();
      }
    }
    ret = JS_DupValue(ctx, this_val);
  } else if(size.width > 0 && size.height > 0) {
    ret = js_mat_new(ctx, size.height, size.width, type);

    m = js_mat_data2(ctx, ret);
  } else {
    return JS_EXCEPTION;
  }

  cv::Mat& mat = *m;

  switch(magic) {
    case 0: {
      mat = cv::Mat::zeros(size, type);
      break;
    }

    case 1: {
      mat = cv::Mat::ones(size, type);
      break;
    }
  }

  return ret;
}

template<class T>
void
js_mat_get(JSContext* ctx, JSValueConst this_val, uint32_t row, uint32_t col, T& value) {
  cv::Mat* m = js_mat_data2(ctx, this_val);

  value = m ? (*m).at<T>(row, col) : T();
}

template<class T, size_t N>
void
js_mat_get(JSContext* ctx, JSValueConst this_val, cv::Vec<int, N> idx, T& value) {
  cv::Mat* m = js_mat_data2(ctx, this_val);

  value = m ? (*m).at<T>(idx) : T();
}

static JSValue
js_mat_get(JSContext* ctx, JSValueConst this_val, uint32_t row, uint32_t col) {
  JSValue ret = JS_EXCEPTION;
  cv::Mat* m;

  if((m = js_mat_data2(ctx, this_val))) {
    uint32_t bytes = m->elemSize();
    size_t channels = mat_channels(*m);
    size_t offset = mat_offset(*m, row, col);

    if(channels == 1) {
      switch(m->type()) {

        case CV_8UC1: {
          uint8_t value;
          js_mat_get(ctx, this_val, row, col, value);
          ret = JS_NewUint32(ctx, value);
          break;
        }

        case CV_16UC1: {
          uint16_t value;
          js_mat_get(ctx, this_val, row, col, value);
          ret = JS_NewUint32(ctx, value);
          break;
        }

        case CV_32SC1: {
          int32_t value;
          js_mat_get(ctx, this_val, row, col, value);
          ret = JS_NewInt32(ctx, value);
          break;
        }

        case CV_32FC1: {
          float value;
          js_mat_get(ctx, this_val, row, col, value);
          ret = JS_NewFloat64(ctx, value);
          break;
        }

        case CV_64FC1: {
          double value;
          js_mat_get(ctx, this_val, row, col, value);
          ret = JS_NewFloat64(ctx, value);
          break;
        }
#if CV_VERSION_MAJOR >= 5
        case CV_64SC1: {
          int64_t value;
          js_mat_get(ctx, this_val, row, col, value);
          ret = JS_NewBigInt64(ctx, value);
          break;
        }
#endif
        default: {
          ret = JS_ThrowTypeError(ctx, "Invalid Mat type %u", m->type());
          break;
        }
      }

    } else {
      JSValue buffer = js_arraybuffer_from(ctx, begin(*m), end(*m));
      TypedArrayType type(*m);

      ret = js_typedarray_new(ctx, buffer, offset, channels, type);
    }

    return ret;
  }

  return JS_UNDEFINED;
}

template<size_t N>
static JSValue
js_mat_at(JSContext* ctx, JSValueConst this_val, const cv::Vec<int, N>& vec) {
  JSValue ret = JS_EXCEPTION;
  cv::Mat* m;

  if((m = js_mat_data2(ctx, this_val))) {
    uint32_t bytes = m->elemSize();
    size_t channels = mat_channels(*m);
    size_t offset = mat_offset<N>(*m, vec);

    if(channels == 1) {
      switch(m->type()) {
        case CV_8UC1: {
          uint8_t value;
          js_mat_get<uint8_t, N>(ctx, this_val, vec, value);
          ret = JS_NewUint32(ctx, value);
          break;
        }

        case CV_16UC1: {
          uint16_t value;
          js_mat_get<uint16_t, N>(ctx, this_val, vec, value);
          ret = JS_NewUint32(ctx, value);
          break;
        }

        case CV_32SC1: {
          int32_t value;
          js_mat_get<int32_t, N>(ctx, this_val, vec, value);
          ret = JS_NewInt32(ctx, value);
          break;
        }

        case CV_32FC1: {
          float value;
          js_mat_get<float, N>(ctx, this_val, vec, value);
          ret = JS_NewFloat64(ctx, value);
          break;
        }

        case CV_64FC1: {
          double value;
          js_mat_get<double, N>(ctx, this_val, vec, value);
          ret = JS_NewFloat64(ctx, value);
          break;
        }
#if CV_VERSION_MAJOR >= 5
        case CV_64SC1: {
          int64_t value;
          js_mat_get<int64_t, N>(ctx, this_val, vec, value);
          ret = JS_NewBigInt64(ctx, value);
          break;
        }
#endif
        default: {
          ret = JS_ThrowTypeError(ctx, "Invalid Mat type %u", m->type());
          break;
        }
      }

    } else {
      JSValue buffer = js_arraybuffer_from(ctx, begin(*m), end(*m));
      TypedArrayType type(*m);

      ret = js_typedarray_new(ctx, buffer, offset, channels, type);
    }

    return ret;
  }

  return JS_UNDEFINED;
}

static int
js_mat_get_wh(JSContext* ctx, JSMatDimensions* size, JSValueConst obj) {
  cv::Mat* m;

  if((m = js_mat_data2(ctx, obj))) {
    size->rows = m->rows;
    size->cols = m->cols;
    return 1;
  }

  return 0;
}

static JSValue
js_mat_at(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSMatData* m;

  if(!(m = js_mat_data2(ctx, this_val)))
    return JS_EXCEPTION;

  JSPointData<double> pt;
  JSValue ret;
  uint32_t row = 0, col = 0;

  if(js_point_read(ctx, argv[0], &pt)) {
    col = pt.x;
    row = pt.y;
  } else if(argc == 2 && m->dims == 2 && JS_IsNumber(argv[0]) && JS_IsNumber(argv[1])) {
    JS_ToUint32(ctx, &row, argv[0]);
    JS_ToUint32(ctx, &col, argv[1]);
    argc -= 2;
    argv += 2;
  } else if(argc == m->dims) {

    switch(m->dims) {
      case 3: {
        cv::Vec<int, 3> vec;

        js_value_to(ctx, argv[0], vec[0]);
        js_value_to(ctx, argv[1], vec[1]);
        js_value_to(ctx, argv[2], vec[2]);

        return js_mat_at<3>(ctx, this_val, vec);
      }
      case 4: {
        cv::Vec<int, 4> vec;

        js_value_to(ctx, argv[0], vec[0]);
        js_value_to(ctx, argv[1], vec[1]);
        js_value_to(ctx, argv[2], vec[2]);
        js_value_to(ctx, argv[3], vec[3]);

        return js_mat_at<4>(ctx, this_val, vec);
      }
    }

  } else if(argc == 1 && js_is_array(ctx, argv[0])) {
    const int64_t len = js_array_length(ctx, argv[0]);

    if(len != m->dims)
      return JS_ThrowInternalError(ctx, "Supplied array has %" PRId64 " items, Mat has %d dimensions", len, m->dims);

    switch(m->dims) {
      case 1: {
        cv::Vec<int, 1> vec;
        js_array_to(ctx, argv[0], vec);
        return js_mat_at<1>(ctx, this_val, vec);
      }

      case 2: {
        cv::Vec<int, 2> vec;
        js_array_to(ctx, argv[0], vec);
        return js_mat_at<2>(ctx, this_val, vec);
      }

      case 3: {
        cv::Vec<int, 3> vec;
        js_array_to(ctx, argv[0], vec);
        return js_mat_at<3>(ctx, this_val, vec);
      }

      case 4: {
        cv::Vec<int, 4> vec;
        js_array_to(ctx, argv[0], vec);
        return js_mat_at<4>(ctx, this_val, vec);
      }
    }

  } else if(argc == 1 && JS_IsNumber(argv[0])) {
    JSMatDimensions dim = {uint32_t(m->rows), uint32_t(m->cols)};
    uint32_t idx;

    JS_ToUint32(ctx, &idx, argv[0]);
    row = idx / dim.cols;
    col = idx % dim.cols;
  }

  return js_mat_get(ctx, this_val, row, col);
}

static JSValue
js_mat_typed_at(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  cv::Mat* m;
  uint32_t row = 0, col = 0;

  if(!(m = js_mat_data2(ctx, this_val)))
    return JS_EXCEPTION;

  // Parse row and col arguments
  if(argc >= 1) {
    JS_ToUint32(ctx, &row, argv[0]);
  }
  if(argc >= 2) {
    JS_ToUint32(ctx, &col, argv[1]);
  }

  // Get the value based on the magic type
  switch(magic) {
    case MAT_TYPED_AT_CHAR: {
      int8_t value = m->at<int8_t>(row, col);
      return JS_NewInt32(ctx, value);
    }
    case MAT_TYPED_AT_UCHAR: {
      uint8_t value = m->at<uint8_t>(row, col);
      return JS_NewUint32(ctx, value);
    }
    case MAT_TYPED_AT_SHORT: {
      int16_t value = m->at<int16_t>(row, col);
      return JS_NewInt32(ctx, value);
    }
    case MAT_TYPED_AT_USHORT: {
      uint16_t value = m->at<uint16_t>(row, col);
      return JS_NewUint32(ctx, value);
    }
    case MAT_TYPED_AT_INT: {
      int32_t value = m->at<int32_t>(row, col);
      return JS_NewInt32(ctx, value);
    }
    case MAT_TYPED_AT_FLOAT: {
      float value = m->at<float>(row, col);
      return JS_NewFloat64(ctx, value);
    }
    case MAT_TYPED_AT_DOUBLE: {
      double value = m->at<double>(row, col);
      return JS_NewFloat64(ctx, value);
    }
    default: return JS_ThrowTypeError(ctx, "Unknown typed accessor");
  }
}

static JSValue
js_mat_typed_ptr(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  cv::Mat* m;
  uint32_t row = 0;

  if(!(m = js_mat_data2(ctx, this_val)))
    return JS_EXCEPTION;

  // Parse row argument (default to 0)
  if(argc >= 1) {
    JS_ToUint32(ctx, &row, argv[0]);
  }

  // Check bounds
  if(row >= (uint32_t)m->rows) {
    return JS_ThrowRangeError(ctx, "Row %u out of bounds (mat has %d rows)", row, m->rows);
  }

  // Create ArrayBuffer from Mat data
  JSValue buf = js_mat_buffer(ctx, this_val);
  if(JS_IsException(buf)) {
    return JS_EXCEPTION;
  }

  // Calculate byte offset for the row
  size_t byte_offset = row * m->step[0];
  size_t length = m->cols * m->channels();

  /* like opencv.js, ptr(row, col) starts at that element and holds its channels only */
  if(argc >= 2) {
    uint32_t col = 0;

    if(JS_ToUint32(ctx, &col, argv[1]))
      return JS_EXCEPTION;

    if(col >= (uint32_t)m->cols) {
      JS_FreeValue(ctx, buf);
      return JS_ThrowRangeError(ctx, "Column %u out of bounds (mat has %d columns)", col, m->cols);
    }

    byte_offset += col * m->elemSize();
    length = m->channels();
  }

  // Get the typed array view based on the magic type
  // For 2D matrices, return a view of one row
  // length is the number of elements in the row (cols for 2D, or appropriate for multi-dimensional)
  JSValue result;
  switch(magic) {
    case MAT_TYPED_PTR_CHAR: {
      result = js_typedarray<int8_t>::from_buffer(ctx, buf, byte_offset, length);
      break;
    }
    case MAT_TYPED_PTR_UCHAR: {
      result = js_typedarray<uint8_t>::from_buffer(ctx, buf, byte_offset, length);
      break;
    }
    case MAT_TYPED_PTR_SHORT: {
      result = js_typedarray<int16_t>::from_buffer(ctx, buf, byte_offset, length);
      break;
    }
    case MAT_TYPED_PTR_USHORT: {
      result = js_typedarray<uint16_t>::from_buffer(ctx, buf, byte_offset, length);
      break;
    }
    case MAT_TYPED_PTR_INT: {
      result = js_typedarray<int32_t>::from_buffer(ctx, buf, byte_offset, length);
      break;
    }
    case MAT_TYPED_PTR_FLOAT: {
      result = js_typedarray<float>::from_buffer(ctx, buf, byte_offset, length);
      break;
    }
    case MAT_TYPED_PTR_DOUBLE: {
      result = js_typedarray<double>::from_buffer(ctx, buf, byte_offset, length);
      break;
    }
    default: JS_FreeValue(ctx, buf); return JS_ThrowTypeError(ctx, "Unknown typed pointer accessor");
  }

  JS_FreeValue(ctx, buf);
  return result;
}

static JSValue
js_mat_set(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  cv::Mat* m;
  uint32_t bytes;

  if(!(m = js_mat_data2(ctx, this_val)))
    return JS_EXCEPTION;

  JSPointData<double> pt;
  JSValue ret;
  int32_t col = -1, row = -1;

  if(js_point_read(ctx, argv[0], &pt)) {
    col = pt.x;
    row = pt.y;
    argc--;
    argv++;
  } else {
    if(argc >= 1) {
      JS_ToInt32(ctx, &row, argv[0]);
      argc--;
      argv++;
    }
    if(argc >= 1) {
      JS_ToInt32(ctx, &col, argv[0]);
      argc--;
      argv++;
    }
  }

  if(argc < 1)
    return JS_ThrowTypeError(ctx, "Mat.set requires a value argument");

  bytes = m->elemSize();

  if(m->type() == CV_32FC1 || m->type() == CV_64FC1) {
    double data;

    if(JS_ToFloat64(ctx, &data, argv[0]))
      return JS_EXCEPTION;

    if(m->depth() == CV_32F)
      (*m).at<float>(row, col) = (float)data;
    else
      (*m).at<double>(row, col) = data;

#if CV_VERSION_MAJOR >= 5
  } else if(m->type() == CV_64SC1) {
    /* bytes==8 here falls outside the bytes<=sizeof(uint) branch below (and
     * used to silently no-op, since that branch's final `else` just
     * returns) - CV_64S is new in 5.0, nothing handled it before. */
    int64_t data;

    if(JS_ToBigInt64(ctx, &data, argv[0]))
      return JS_EXCEPTION;

    (*m).at<int64_t>(row, col) = data;
#endif
  } else if(bytes <= sizeof(uint)) {
    uint32_t data, mask = (1LU << (bytes * 8)) - 1;

    if(JS_ToUint32(ctx, &data, argv[0]))
      return JS_EXCEPTION;

    if(bytes <= 1) {
      uint8_t* p = &(*m).at<uint8_t>(row, col);
      *p = (uint8_t)data & mask;
    } else if(bytes <= 2) {
      uint16_t* p = &(*m).at<uint16_t>(row, col);
      *p = (uint16_t)data & mask;
    } else if(bytes <= 4) {
      int* p = &(*m).at<int>(row, col);
      *p = (int)data & mask;
    }

  } else
    return JS_UNDEFINED;

  return JS_UNDEFINED;
}

static JSValue
js_mat_set_to(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSMatData* m;

  if(!(m = js_mat_data2(ctx, this_val)))
    return JS_EXCEPTION;

  JSInputArray mask = cv::noArray();

  if(argc > 1)
    mask = js_cv_inputarray(ctx, argv[1]);

  /* opencv.js: setTo(Scalar[, mask]), returning nothing. A bare number is
   * not part of that API, it is taken as cv::Scalar(v) like C++ does (the
   * first channel only), which keeps m.setTo(255) on a mask working */
  cv::Scalar value;

  if(JS_IsNumber(argv[0])) {
    double v;

    js_value_to(ctx, argv[0], v);
    value = cv::Scalar(v);
  } else
    js_scalar_read(ctx, argv[0], value);

  m->setTo(value, mask);

  return JS_UNDEFINED;
}

// The value produced by mat.size(): a cv.Size (when the Mat has
// conventional 2D cols/rows) with each dimension also available by index
// (mat.size[i]), or, for a Mat where cols/rows aren't meaningful, a plain
// array of per-dimension sizes.
static JSValue
js_mat_size_value(JSContext* ctx, cv::Mat* m) {
  JSValue ret;

  if(m->cols != -1 && m->rows != -1) {
    ret = js_size_new(ctx, m->cols, m->rows);

    for(int i = 0; i < m->dims; ++i)
      JS_DefinePropertyValueUint32(ctx, ret, i, JS_NewInt32(ctx, m->size[i]), JS_PROP_CONFIGURABLE);

  } else {
    std::vector<int> sizes;

    for(int i = 0; i < m->dims; ++i)
      sizes.push_back(m->size[i]);

    ret = js_array_from(ctx, sizes);
  }

  return ret;
}

static JSValue
js_mat_get_props(JSContext* ctx, JSValueConst this_val, int magic) {
  cv::Mat* m;
  JSValue ret = JS_UNDEFINED;

  if(!(m = js_mat_data2(ctx, this_val)))
    return JS_EXCEPTION;

  /* if(m->empty())
     return JS_NULL;*/

  switch(magic) {
    case PROP_COLS: {
      ret = JS_NewInt32(ctx, m->cols);
      break;
    }

    case PROP_ROWS: {
      ret = JS_NewInt32(ctx, m->rows);
      break;
    }

    case PROP_DIMS: {
      ret = JS_NewUint32(ctx, m->dims);
      break;
    }

      /*case PROP_TOTAL: {
        ret = JS_NewFloat64(ctx, m->total());
        break;
      }*/

    case PROP_MATSIZE: {
      std::vector<int> sizes;

      for(int i = 0; i < m->dims; ++i)
        sizes.push_back(m->size[i]);

      ret = js_array_from(ctx, sizes);
      break;
    }

    case PROP_SUBMATRIX: {
      ret = JS_NewBool(ctx, m->isSubmatrix());
      break;
    }

    case PROP_STEP: {
      std::vector<int> steps;

      /* opencv.js's getMatStep() (modules/js/src/core_bindings.cpp) loops
       * i < mat.dims, one entry per dimension - `dims - 1` here silently
       * dropped the last dimension's stride. See BUGS:
       * mat-step-drops-last-dimension. */
      for(int i = 0; i < m->dims; ++i)
        steps.push_back(m->step[i]);

      ret = js_array_from(ctx, steps);
      break;
    }
  }

  return ret;
}

static JSValue
js_mat_tostring(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  cv::Mat* m = js_mat_data2(ctx, this_val);
  int x, y, i = 0;
  std::ostringstream os;
  std::string str;

  if(!m)
    return JS_EXCEPTION;

  os << "Mat(";

  if(false && (m->rows > 0 && m->cols > 0) && m->dims == 2) {
    os << m->rows << ", " << m->cols;
  } else {
    std::vector<std::string> sizeStrs = js_mat_dimensions(*m);
    os << "[" << join(sizeStrs.cbegin(), sizeStrs.cend(), ", ") << "]";
  }

  if(m->depth() == CV_8U || m->channels() > 1) {
    const char* tstr;

    os << ", ";

    switch(m->depth()) {
      case CV_8U: tstr = "CV_8U"; break;
      case CV_8S: tstr = "CV_8S"; break;
      case CV_16U: tstr = "CV_16U"; break;
      case CV_16S: tstr = "CV_16S"; break;
      case CV_32S: tstr = "CV_32S"; break;
      case CV_32F: tstr = "CV_32F"; break;
      case CV_64F: tstr = "CV_64F"; break;
#if CV_VERSION_MAJOR >= 5
      case CV_16BF: tstr = "CV_16BF"; break;
      case CV_Bool: tstr = "CV_Bool"; break;
      case CV_64U: tstr = "CV_64U"; break;
      case CV_64S: tstr = "CV_64S"; break;
      case CV_32U: tstr = "CV_32U"; break;
#endif
      default: tstr = "?"; break;
    }
    os << tstr << 'C' << m->channels() << ")" /*<< std::endl*/;
  } else {
    os << "Mat[";

    for(y = 0; y < m->rows; y++) {
      os << "\n  ";

      for(x = 0; x < m->cols; x++) {
        if(x > 0)
          os << ',';

        if(m->type() == CV_32FC1)
          os << m->at<float>(y, x);
        else
          os << std::setfill('0') << std::setbase(16) << std::setw(m->type() == CV_8UC4 ? 8 : m->type() == CV_8UC1 ? 2 : 6) << m->at<int>(y, x);
      }
    }

    os << ']' /*<< std::endl*/;
  }

  if(m->cols && m->rows) {
    os << ' ';
    os << (void*)m->elemSize();
    os << "x";
    os << (void*)m->total();
    os << " @";
    os << (void*)m->ptr();
  }

  str = os.str();

  return JS_NewStringLen(ctx, str.data(), str.size());
}

const JSCFunctionListEntry js_mat_tostring_tag[] = {
    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "Mat", JS_PROP_CONFIGURABLE),
};

static JSValue
js_mat_inspect(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSMatData* mat = js_mat_data2(ctx, this_val);
  JSValue obj = JS_NewObject(ctx /*, js_mat_class_id*/);

  JS_DefinePropertyValueStr(ctx, obj, "cols", JS_NewInt32(ctx, mat->cols), JS_PROP_ENUMERABLE);
  JS_DefinePropertyValueStr(ctx, obj, "rows", JS_NewInt32(ctx, mat->rows), JS_PROP_ENUMERABLE);
  JS_DefinePropertyValueStr(ctx, obj, "depth", JS_NewUint32(ctx, mat->depth()), JS_PROP_ENUMERABLE);
  JS_DefinePropertyValueStr(ctx, obj, "channels", JS_NewUint32(ctx, mat->channels()), JS_PROP_ENUMERABLE);

  JS_SetPropertyFunctionList(ctx, obj, js_mat_tostring_tag, 1);

  return obj;
}

static JSValue
js_mat_getrotationmatrix2d(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSPointData<double> s;

  double angle = 0, scale = 1;
  cv::Mat m;

  JSValue ret;
  if(argc == 0)
    return JS_EXCEPTION;
  if(argc > 0) {
    s = js_point_get(ctx, argv[0]);
    if(argc > 1) {
      JS_ToFloat64(ctx, &angle, argv[1]);
      if(argc > 2) {
        JS_ToFloat64(ctx, &scale, argv[2]);
      }
    }
  }

  m = cv::getRotationMatrix2D(s, angle, scale);

  ret = js_mat_wrap(ctx, m);
  return ret;
}

static JSValue
js_mat_convert_to(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSMatData *m, *output;
  int32_t rtype;
  double alpha = 1, beta = 0;

  m = js_mat_data2(ctx, this_val);
  output = js_mat_data2(ctx, argv[0]);

  if(m == nullptr || output == nullptr)
    return JS_EXCEPTION;

  JS_ToInt32(ctx, &rtype, argv[1]);

  if(argc >= 3)
    JS_ToFloat64(ctx, &alpha, argv[2]);

  if(argc >= 4)
    JS_ToFloat64(ctx, &beta, argv[3]);

  m->convertTo(*output, rtype, alpha, beta);

  return JS_UNDEFINED;
}

static JSValue
js_mat_copy_to(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSInputArray /*output,*/ mask = cv::noArray();
  JSMatData* m = js_mat_data2(ctx, this_val);
  JSOutputArray output = js_cv_outputarray(ctx, argv[0]);

  if(js_is_noarray(output))
    return JS_ThrowInternalError(ctx, "argument 1 not an array!");

  if(argc > 1)
    mask = js_cv_inputarray(ctx, argv[1]);

  try {
    if(!js_is_noarray(mask))
      m->copyTo(output, mask);
    else
      m->copyTo(output);
  } catch(const cv::Exception& e) { return js_cv_throw(ctx, e); }

  return JS_UNDEFINED;
}

static JSValue
js_mat_reshape(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  int32_t cn, rows = 0;
  JSValue ret = JS_EXCEPTION;
  JSMatData mat, *m = js_mat_data2(ctx, this_val);

  if(m == nullptr || argc < 1)
    return ret;

  if(argc >= 1 && JS_IsNumber(argv[0])) {
    JS_ToInt32(ctx, &cn, argv[0]);
    argv++;
    argc--;
  } else {
    cn = m->channels();
  }

  if(argc >= 1) {
    std::vector<int> newshape;

    if(js_is_array(ctx, argv[0])) {
      js_array_to(ctx, argv[0], newshape);

      if(argc >= 2 && JS_IsNumber(argv[1])) {
        uint32_t ndims;
        JS_ToUint32(ctx, &ndims, argv[1]);

        if(ndims > newshape.size())
          return JS_EXCEPTION;

        mat = m->reshape(cn, ndims, &newshape[0]);
      } else {
        mat = m->reshape(cn, newshape);
      }
    } else if(JS_IsNumber(argv[0])) {
      JS_ToInt32(ctx, &rows, argv[0]);
      mat = m->reshape(cn, rows);
    }

    ret = js_mat_wrap(ctx, mat);
  }

  return ret;
}

static JSValue
js_mat_getumat(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  JSMatData* m;
  JSUMatData umat;
  int32_t accessFlags, usageFlags = cv::USAGE_DEFAULT;
  JSValue ret = JS_EXCEPTION;

  m = js_mat_data2(ctx, this_val);

  if(m == nullptr || argc < 1)
    return ret;

  if(js_umat_class_id == 0)
    return JS_NULL;

  JS_ToInt32(ctx, &accessFlags, argv[0]);

  if(argc > 1)
    JS_ToInt32(ctx, &usageFlags, argv[1]);

  umat = m->getUMat(cv::AccessFlag(accessFlags), cv::UMatUsageFlags(usageFlags));

  return js_umat_wrap(ctx, umat);
}

static JSValue
js_mat_class_func(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  return js_mat_expr(ctx, argv[0], argc - 1, argv + 1, magic);
}

static JSValue
js_mat_fill(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSMatData* m;

  m = js_mat_data2(ctx, this_val);

  if(m == nullptr)
    return JS_EXCEPTION;

  if(m->empty() || m->rows == 0 || m->cols == 0)
    return JS_EXCEPTION;

  cv::Mat& mat = *m;

  switch(magic) {
    case 0: {
      mat = cv::Mat::zeros(mat.rows, mat.cols, mat.type());
      break;
    }

    case 1: {
      mat = cv::Mat::ones(mat.rows, mat.cols, mat.type());
      break;
    }
  }

  return JS_DupValue(ctx, this_val);
}

static JSValue
js_mat_class_create(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSValue ret = JS_UNDEFINED;
  int index = 0;
  const auto& [sizes, type] = js_mat_params2(ctx, index, argc, argv);

  if(sizes.empty())
    return JS_EXCEPTION;

  switch(magic) {
    case 0: {
      ret = js_mat_wrap(ctx, cv::Mat::zeros(sizes.size(), sizes.data(), type));
      break;
    }

    case 1: {
      ret = js_mat_wrap(ctx, cv::Mat::ones(sizes.size(), sizes.data(), type));
      break;
    }

    case 2: {
      if(sizes.size() == 2)
        ret = js_mat_wrap(ctx, cv::Mat::eye(sizes[0], sizes[1], type));
      break;
    }
  }

  return ret;
}

static JSValue
js_mat_buffer(JSContext* ctx, JSValueConst this_val) {
  JSMatData* m;
  JSValue buf = JS_NULL;
  size_t byte_size;

  if(!(m = js_mat_data2(ctx, this_val)))
    return JS_EXCEPTION;

  byte_size = mat_bytesize(*m);

  if(byte_size == 0)
    byte_size = end(*m) - begin(*m);

  if(byte_size == 0)
    byte_size = m->elemSize() * m->total();

  if(byte_size) {
    JSMatData* mat = static_cast<JSMatData*>(js_mallocz(ctx, sizeof(JSMatData)));

    new(mat) cv::Mat(*m);

    buf = js_arraybuffer_from(ctx, mat_ptr(*mat), mat_ptr(*mat) + byte_size, *(JSFreeArrayBufferDataFunc*)&js_mat_free_func, (void*)mat);
  }

  return buf;
}

static JSValue
js_mat_array(JSContext* ctx, JSValueConst this_val) {
  JSMatData* m;
  const char* ctor;
  JSValue buffer, typed_array, ret;

  if(!(m = js_mat_data2(ctx, this_val)))
    return JS_EXCEPTION;

  TypedArrayType type(*m);

  buffer = js_mat_buffer(ctx, this_val);
  ret = JS_NewArray(ctx);

  for(uint32_t y = 0; y < m->rows; ++y) {
    typed_array = js_typedarray_new(ctx, buffer, y * m->step, m->channels() * m->cols, type);

    JS_SetPropertyUint32(ctx, ret, y, typed_array);
  }

  return ret;
}

// Typed data view getter (opencv.js compatible)
// magic = element size in bytes (1, 2, 4, or 8)
template<typename T>
static JSValue
js_mat_typedarray(JSContext* ctx, JSValueConst this_val, int magic) {
  JSMatData* m;
  if(!(m = js_mat_data2(ctx, this_val)))
    return JS_EXCEPTION;
  JSValue buffer = js_mat_buffer(ctx, this_val);
  size_t total_bytes = m->total() * m->elemSize();
  size_t element_count = total_bytes / sizeof(T);
  return js_typedarray<T>::from_buffer(ctx, buffer, 0, element_count);
}

JSValue
js_mat_call(JSContext* ctx, JSValueConst func_obj, JSValueConst this_val, int argc, JSValueConst argv[], int flags) {
  JSRectData<int> rect;
  JSMatData* src;
  std::vector<cv::Range> ranges;
  cv::Mat mat;

  if((src = js_mat_data2(ctx, func_obj)) == nullptr)
    return JS_EXCEPTION;

  if(argc == 1 && js_rect_read(ctx, argv[0], &rect)) {
      rect.x = std::max(0, std::min(rect.x, src->cols));
      rect.y = std::max(0, std::min(rect.y, src->rows));
      rect.width = std::max(0, std::min(rect.width, src->cols - rect.x));
      rect.height = std::max(0, std::min(rect.height, src->rows - rect.y));
      mat = src->operator()(rect);
    }
  else if(argc == 1 && js_is_array(ctx, argv[0]) && js_array_to(ctx, argv[0], ranges)) {
    mat = src->operator()(ranges);
  } else if(js_arguments_to(ctx, argc, argv, ranges) > 0) {
    mat = src->operator()(ranges);
  } else {
    return JS_ThrowTypeError(ctx, "cv::Mat(): argument 1 expecting Rect or Array<Ranges>");
  }

  return js_mat_wrap(ctx, mat);
}

void
js_mat_finalizer(JSRuntime* rt, JSValue val) {
  JSMatData* s;

  if((s = static_cast<JSMatData*>(JS_GetOpaque(val, js_mat_class_id)))) {
    s->~JSMatData();

    js_deallocate(rt, s);
  }
}

typedef struct {
  JSValue obj, buf;
  uint32_t row, col;
  int magic;
  TypedArrayType type;
} JSMatIteratorData;

JSMatIteratorData*
js_mat_iterator_data(JSValueConst val) {
  return static_cast<JSMatIteratorData*>(JS_GetOpaque(val, js_mat_iterator_class_id));
}

JSValue
js_mat_iterator_new(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], int magic) {
  JSValue enum_obj, mat;
  JSMatData* m;
  JSMatIteratorData* it;

  if(!(m = js_mat_data(this_val)))
    return JS_EXCEPTION;

  mat = JS_DupValue(ctx, this_val);

  if(!JS_IsException(mat)) {
    enum_obj = JS_NewObjectProtoClass(ctx, mat_iterator_proto, js_mat_iterator_class_id);

    if(!JS_IsException(enum_obj)) {
      it = js_allocate<JSMatIteratorData>(ctx);

      it->obj = mat;
      it->buf = m->empty() ? JS_UNDEFINED : js_mat_buffer(ctx, this_val);
      it->row = 0;
      it->col = 0;
      it->magic = magic;
      it->type = TypedArrayType(*m);

      // printf("js_mat_iterator_new type=%s\n", it->type.constructor_name().c_str());

      JS_SetOpaque(/*ctx, */ enum_obj, it);
      return enum_obj;
    }

    JS_FreeValue(ctx, enum_obj);
  }

  JS_FreeValue(ctx, mat);
  return JS_EXCEPTION;
}

void
js_mat_iterator_dump(JSMatIteratorData* it) {
  std::cout << "MatIterator { row: " << it->row << ", col: " << it->col << ", magic: " << it->magic << ", type: " << it->type << " }" << std::endl;
}

JSValue
js_mat_iterator_next(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[], BOOL* pdone, int magic) {
  JSMatIteratorData* it;
  JSValue ret = JS_UNDEFINED;
  *pdone = FALSE;

  if((it = js_mat_iterator_data(this_val))) {
    JSMatData* m;
    uint32_t row, col;
    size_t offset, channels;
    JSMatDimensions dim;

    if((m = js_mat_data2(ctx, it->obj)) == nullptr)
      return JS_EXCEPTION;

    dim = mat_dimensions(*m);

    /*std::cout << "mat_dimensions(*m) = " << dim.cols << "x" << dim.rows << std::endl;
     * js_mat_iterator_dump(it);*/

    row = it->row;
    col = it->col;

    if(row >= m->rows) {
      JS_FreeValue(ctx, it->obj);
      it->obj = JS_UNDEFINED;

    done:
      *pdone = TRUE;
      return JS_UNDEFINED;
    }

    if(col + 1 < dim.cols) {
      it->col = col + 1;
    } else {
      it->col = 0;
      it->row = row + 1;
    }

    *pdone = FALSE;
    channels = mat_channels(*m);
    offset = mat_offset(*m, row, col);

    switch(it->magic) {
      case MAT_ITERATOR_KEYS: {
        std::array<uint32_t, 2> pos = {row, col};
        ret = js_array_from(ctx, pos);
        break;
      }

      case MAT_ITERATOR_VALUES: {
        TypedArrayType type(*m);

        /* if(channels == 1)
           return js_mat_get(ctx, it->obj, row, col);*/

        ret = js_typedarray_new(ctx, it->buf, offset, channels, type);
        break;
      }

      case MAT_ITERATOR_ENTRIES: {
        JSValue value =
            /*channels == 1 ? js_mat_get(ctx, it->obj, row, col) :*/ js_typedarray_new(ctx, it->buf, offset, channels, TypedArrayType(*m));

        std::array<uint32_t, 2> pos = {row, col};
        std::array<JSValue, 2> entry = {js_array_from(ctx, pos), value};
        ret = js_array_from(ctx, entry);
        break;
      }
    }
  }

  return ret;
}

void
js_mat_iterator_finalizer(JSRuntime* rt, JSValue val) {
  JSMatIteratorData* it = js_mat_iterator_data(val);

  if(it) {
    JS_FreeValueRT(rt, it->obj);
    JS_FreeValueRT(rt, it->buf);
    js_deallocate(rt, it);
  }
}

static JSValue
js_mat_iterator_dup(JSContext* ctx, JSValueConst this_val, int argc, JSValueConst argv[]) {
  return JS_DupValue(ctx, this_val);
}

JSClassDef js_mat_class = {
    .class_name = "Mat",
    .finalizer = js_mat_finalizer,
    .call = js_mat_call,
};

JSClassDef js_mat_iterator_class = {
    .class_name = "MatIterator",
    .finalizer = js_mat_iterator_finalizer,
};

const JSCFunctionListEntry js_mat_proto_funcs[] = {
    JS_CGETSET_MAGIC_DEF("cols", js_mat_get_props, NULL, PROP_COLS),
    JS_CGETSET_MAGIC_DEF("rows", js_mat_get_props, NULL, PROP_ROWS),
    JS_CGETSET_MAGIC_DEF("dims", js_mat_get_props, NULL, PROP_DIMS),
    JS_CGETSET_MAGIC_DEF("matSize", js_mat_get_props, NULL, PROP_MATSIZE),
    JS_CGETSET_MAGIC_DEF("submatrix", js_mat_get_props, NULL, PROP_SUBMATRIX),
    JS_CGETSET_MAGIC_DEF("step", js_mat_get_props, NULL, PROP_STEP),
    JS_CGETSET_DEF("buffer", js_mat_buffer, NULL),
    // JS_CGETSET_DEF("array", js_mat_array, NULL), // disabled: use typed data views instead
    JS_CGETSET_MAGIC_DEF("data", js_mat_typedarray<uint8_t>, NULL, 1),
    JS_CGETSET_MAGIC_DEF("data8S", js_mat_typedarray<int8_t>, NULL, 1),
    JS_CGETSET_MAGIC_DEF("data16U", js_mat_typedarray<uint16_t>, NULL, 2),
    JS_CGETSET_MAGIC_DEF("data16S", js_mat_typedarray<int16_t>, NULL, 2),
    JS_CGETSET_MAGIC_DEF("data32S", js_mat_typedarray<int32_t>, NULL, 4),
    JS_CGETSET_MAGIC_DEF("data32F", js_mat_typedarray<float>, NULL, 4),
    JS_CGETSET_MAGIC_DEF("data64F", js_mat_typedarray<double>, NULL, 8),

    JS_CFUNC_MAGIC_DEF("create", 1, js_mat_funcs, METHOD_CREATE),

    JS_CFUNC_MAGIC_DEF("total", 0, js_mat_funcs, METHOD_TOTAL),
    JS_CFUNC_MAGIC_DEF("col", 1, js_mat_funcs, METHOD_COL),
    JS_CFUNC_MAGIC_DEF("row", 1, js_mat_funcs, METHOD_ROW),
    JS_CFUNC_MAGIC_DEF("colRange", 2, js_mat_funcs, METHOD_COL_RANGE),
    JS_CFUNC_MAGIC_DEF("rowRange", 2, js_mat_funcs, METHOD_ROW_RANGE),
    JS_CFUNC_MAGIC_DEF("clone", 0, js_mat_funcs, METHOD_CLONE),
    JS_CFUNC_MAGIC_DEF("roi", 0, js_mat_funcs, METHOD_ROI),
    JS_CFUNC_MAGIC_DEF("release", 0, js_mat_funcs, METHOD_RELEASE),
    JS_CFUNC_MAGIC_DEF("delete", 0, js_mat_funcs, METHOD_DELETE),
    JS_CFUNC_MAGIC_DEF("dup", 0, js_mat_funcs, METHOD_DUP),
    JS_CFUNC_MAGIC_DEF("clear", 0, js_mat_funcs, METHOD_CLEAR),
    JS_CFUNC_MAGIC_DEF("reset", 0, js_mat_funcs, METHOD_RESET),
    JS_CFUNC_MAGIC_DEF("resize", 1, js_mat_funcs, METHOD_RESIZE),
    JS_CFUNC_MAGIC_DEF("step1", 0, js_mat_funcs, METHOD_STEP1),
    JS_CFUNC_MAGIC_DEF("locateROI", 0, js_mat_funcs, METHOD_LOCATE_ROI),
    JS_CFUNC_MAGIC_DEF("ptr", 0, js_mat_funcs, METHOD_PTR),

    JS_CFUNC_MAGIC_DEF("inv", 1, js_mat_funcs, METHOD_INV),

    JS_CFUNC_MAGIC_DEF("channels", 0, js_mat_funcs, METHOD_CHANNELS),
    JS_CFUNC_MAGIC_DEF("type", 0, js_mat_funcs, METHOD_TYPE),
    JS_CFUNC_MAGIC_DEF("depth", 0, js_mat_funcs, METHOD_DEPTH),
    JS_CFUNC_MAGIC_DEF("size", 0, js_mat_funcs, METHOD_SIZE),
    JS_CFUNC_MAGIC_DEF("empty", 0, js_mat_funcs, METHOD_EMPTY),
    JS_CFUNC_MAGIC_DEF("isContinuous", 0, js_mat_funcs, METHOD_CONTINUOUS),
    JS_CFUNC_MAGIC_DEF("elemSize", 0, js_mat_funcs, METHOD_ELEMSIZE),
    JS_CFUNC_MAGIC_DEF("elemSize1", 0, js_mat_funcs, METHOD_ELEMSIZE1),
    JS_CFUNC_MAGIC_DEF("diag", 0, js_mat_funcs, METHOD_DIAG),

    JS_CFUNC_MAGIC_DEF("charAt", 2, js_mat_typed_at, MAT_TYPED_AT_CHAR),
    JS_CFUNC_MAGIC_DEF("ucharAt", 2, js_mat_typed_at, MAT_TYPED_AT_UCHAR),
    JS_CFUNC_MAGIC_DEF("shortAt", 2, js_mat_typed_at, MAT_TYPED_AT_SHORT),
    JS_CFUNC_MAGIC_DEF("ushortAt", 2, js_mat_typed_at, MAT_TYPED_AT_USHORT),
    JS_CFUNC_MAGIC_DEF("intAt", 2, js_mat_typed_at, MAT_TYPED_AT_INT),
    JS_CFUNC_MAGIC_DEF("floatAt", 2, js_mat_typed_at, MAT_TYPED_AT_FLOAT),
    JS_CFUNC_MAGIC_DEF("doubleAt", 2, js_mat_typed_at, MAT_TYPED_AT_DOUBLE),

    JS_CFUNC_MAGIC_DEF("charPtr", 1, js_mat_typed_ptr, MAT_TYPED_PTR_CHAR),
    JS_CFUNC_MAGIC_DEF("ucharPtr", 1, js_mat_typed_ptr, MAT_TYPED_PTR_UCHAR),
    JS_CFUNC_MAGIC_DEF("shortPtr", 1, js_mat_typed_ptr, MAT_TYPED_PTR_SHORT),
    JS_CFUNC_MAGIC_DEF("ushortPtr", 1, js_mat_typed_ptr, MAT_TYPED_PTR_USHORT),
    JS_CFUNC_MAGIC_DEF("intPtr", 1, js_mat_typed_ptr, MAT_TYPED_PTR_INT),
    JS_CFUNC_MAGIC_DEF("floatPtr", 1, js_mat_typed_ptr, MAT_TYPED_PTR_FLOAT),
    JS_CFUNC_MAGIC_DEF("doublePtr", 1, js_mat_typed_ptr, MAT_TYPED_PTR_DOUBLE),

    JS_CFUNC_MAGIC_DEF("and", 2, js_mat_expr, MAT_EXPR_AND),
    JS_CFUNC_MAGIC_DEF("or", 2, js_mat_expr, MAT_EXPR_OR),
    JS_CFUNC_MAGIC_DEF("xor", 3, js_mat_expr, MAT_EXPR_XOR),
    JS_CFUNC_MAGIC_DEF("add", 3, js_mat_expr, MAT_EXPR_ADD),
    JS_CFUNC_MAGIC_DEF("sub", 3, js_mat_expr, MAT_EXPR_SUB),
    JS_CFUNC_MAGIC_DEF("mul", 3, js_mat_expr, MAT_EXPR_MUL),
    JS_CFUNC_MAGIC_DEF("div", 3, js_mat_expr, MAT_EXPR_DIV),

    JS_CFUNC_MAGIC_DEF("zero", 2, js_mat_fill, 0),
    JS_CFUNC_MAGIC_DEF("one", 2, js_mat_fill, 1),

    JS_CFUNC_DEF("toString", 0, js_mat_tostring),
    JS_CFUNC_DEF("at", 1, js_mat_at),
    JS_CFUNC_DEF("set", 3, js_mat_set),
    JS_CFUNC_DEF("setTo", 1, js_mat_set_to),
    JS_CFUNC_DEF("convertTo", 2, js_mat_convert_to),
    JS_CFUNC_DEF("copyTo", 1, js_mat_copy_to),
    JS_CFUNC_DEF("reshape", 1, js_mat_reshape),
    JS_CFUNC_DEF("getUMat", 1, js_mat_getumat),
    JS_CFUNC_MAGIC_DEF("keys", 0, js_mat_iterator_new, MAT_ITERATOR_KEYS),
    JS_CFUNC_MAGIC_DEF("values", 0, js_mat_iterator_new, MAT_ITERATOR_VALUES),
    JS_CFUNC_MAGIC_DEF("entries", 0, js_mat_iterator_new, MAT_ITERATOR_ENTRIES),
    JS_ALIAS_DEF("[Symbol.iterator]", "values"),
    JS_ALIAS_DEF("[Symbol.toPrimitive]", "toString"),

    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "Mat", JS_PROP_CONFIGURABLE),
};

const JSCFunctionListEntry js_mat_iterator_proto_funcs[] = {
    JS_ITERATOR_NEXT_DEF("next", 0, js_mat_iterator_next, 0),
    JS_PROP_STRING_DEF("[Symbol.toStringTag]", "MatIterator", JS_PROP_CONFIGURABLE),
    JS_CFUNC_DEF("[Symbol.iterator]", 0, js_mat_iterator_dup),

};

const JSCFunctionListEntry js_mat_static_funcs[] = {
    JS_CFUNC_DEF("getRotationMatrix2D", 3, js_mat_getrotationmatrix2d),
    JS_CFUNC_MAGIC_DEF("add", 2, js_mat_class_func, MAT_EXPR_ADD),
    JS_CFUNC_MAGIC_DEF("sub", 2, js_mat_class_func, MAT_EXPR_SUB),
    JS_CFUNC_MAGIC_DEF("mul", 2, js_mat_class_func, MAT_EXPR_MUL),
    JS_CFUNC_MAGIC_DEF("div", 2, js_mat_class_func, MAT_EXPR_DIV),
    JS_CFUNC_MAGIC_DEF("and", 2, js_mat_class_func, MAT_EXPR_AND),
    JS_CFUNC_MAGIC_DEF("or", 2, js_mat_class_func, MAT_EXPR_OR),
    JS_CFUNC_MAGIC_DEF("xor", 3, js_mat_class_func, MAT_EXPR_XOR),
    JS_CFUNC_MAGIC_DEF("zeros", 1, js_mat_class_create, 0),
    JS_CFUNC_MAGIC_DEF("ones", 1, js_mat_class_create, 1),
    JS_CFUNC_MAGIC_DEF("eye", 1, js_mat_class_create, 2),
    // JS_PROP_INT32_DEF("CV_8U", CV_MAKETYPE(CV_8U, 1), JS_PROP_ENUMERABLE),
};

int
js_mat_init(JSContext* ctx, JSModuleDef* m) {
  if(js_mat_class_id == 0) {
    /* create the Mat class */
    JS_NewClassID(&js_mat_class_id);
    JS_NewClassID(&js_mat_iterator_class_id);
    JS_NewClass(JS_GetRuntime(ctx), js_mat_class_id, &js_mat_class);
    JS_NewClass(JS_GetRuntime(ctx), js_mat_iterator_class_id, &js_mat_iterator_class);

    mat_proto = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, mat_proto, js_mat_proto_funcs, countof(js_mat_proto_funcs));
    JS_SetClassProto(ctx, js_mat_class_id, mat_proto);

    mat_iterator_proto = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, mat_iterator_proto, js_mat_iterator_proto_funcs, countof(js_mat_iterator_proto_funcs));
    JS_SetClassProto(ctx, js_mat_iterator_class_id, mat_iterator_proto);

    mat_class = JS_NewCFunction2(ctx, js_mat_constructor, "Mat", 2, JS_CFUNC_constructor, 0);
    /* set proto.constructor and ctor.prototype */
    JS_SetConstructor(ctx, mat_class, mat_proto);

    JS_SetPropertyFunctionList(ctx, mat_class, js_mat_static_funcs, countof(js_mat_static_funcs));

    js_object_inspect(ctx, mat_proto, js_mat_inspect);

    /*   JSValue g = JS_GetGlobalObject(ctx);
       int32array_ctor = JS_GetProperty(ctx, g, JS_ATOM_Int32Array);
       int32array_proto = JS_GetPrototype(ctx, int32array_ctor);

       JS_FreeValue(ctx, g);*/
  }

  if(m)
    JS_SetModuleExport(ctx, m, "Mat", mat_class);
  return 0;
}

extern "C" void
js_mat_export(JSContext* ctx, JSModuleDef* m) {
  JS_AddModuleExport(ctx, m, "Mat");
}

#if defined(JS_MAT_MODULE)
#define JS_INIT_MODULE VISIBLE js_init_module
#else
#define JS_INIT_MODULE js_init_module_mat
#endif

extern "C" JSModuleDef*
JS_INIT_MODULE(JSContext* ctx, const char* module_name) {
  JSModuleDef* m;
  if(!(m = JS_NewCModule(ctx, module_name, &js_mat_init)))
    return NULL;
  js_mat_export(ctx, m);
  return m;
}
