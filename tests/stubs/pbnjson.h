#pragma once

// Just enough of pbnjson and glib to build the SMP module on a host that doesn't have them. No JSON is built.
// jboolean_true and jboolean_false are left out on purpose: webOS 3 doesn't have them, so the module must not use them.

#include <assert.h>
#include <stddef.h>

typedef void *jvalue_ref;
typedef char gchar;

static inline jvalue_ref j_any(int first, ...) {
    (void) first;
    return NULL;
}

#define jobject_create() j_any(0)
#define jobject_create_var(...) j_any(0, __VA_ARGS__)
#define jarray_create_var(...) j_any(0, __VA_ARGS__)
#define jkeyval(k, v) j_any(0, k, v)
#define jobject_set(o, k, v) ((void) j_any(0, o, k, v))
#define jnumber_create_i32(v) j_any(0, (int) (v))
#define jnumber_create_i64(v) j_any(0, (int) (v))
#define jnumber_create_f64(v) j_any(0, (double) (v))
#define jboolean_create(v) j_any(0, (int) (v))
#define jstring_create(v) j_any(0, v)
#define j_cstr_to_jval(v) j_any(0, v)
#define J_CSTR_TO_JVAL(v) j_any(0, v)
#define J_CSTR_TO_BUF(v) (v)
#define J_END_OBJ_DECL NULL
#define J_END_ARRAY_DECL NULL
#define j_release(v) ((void) (v))
#define jvalue_stringify(v) ((void) (v), "{}")
#define g_base64_encode(d, l) ((void) (d), (gchar *) NULL)
#define g_free(p) ((void) (p))
