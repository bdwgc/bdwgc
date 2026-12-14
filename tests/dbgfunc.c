/* A dedicated test of `GC_debug_` API functions. */

#ifdef HAVE_CONFIG_H
#  include "config.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef GC_DEBUG
#  define GC_DEBUG
#endif

#include "gc.h"
#include "gc/gc_inline.h"
#include "gc/gc_mark.h"
#include "gc/gc_typed.h"

#ifndef GC_NO_FINALIZATION
#  include "gc/javaxfc.h"
#endif

#ifdef GC_GCJ_SUPPORT
#  include "gc/gc_gcj.h"
#endif

#ifndef NTHREADS
/* A number of times to rerun all the test cases. */
#  define NTHREADS 5
#endif

#define TEST_ASSERT(e)                                                    \
  if (!(e)) {                                                             \
    fprintf(stderr, "Assertion failure: %s:%d, %s\n", __FILE__, __LINE__, \
            #e);                                                          \
    exit(1);                                                              \
  }

#define CHECK_OUT_OF_MEMORY(p)            \
  do {                                    \
    if (NULL == (p)) {                    \
      fprintf(stderr, "Out of memory\n"); \
      exit(69);                           \
    }                                     \
  } while (0)

#ifndef GC_NO_FINALIZATION
/* Test data for the finalizer. */
static int finalizer_called;
static void *finalizer_obj;

/* Simple finalizer function. */
static void GC_CALLBACK
test_finalizer(void *obj, void *client_data)
{
  finalizer_called++;
  finalizer_obj = client_data != NULL ? client_data : obj;
}
#endif

static void
test_debug_free(void)
{
  void *p;

  /* Test freeing `NULL` - should not crash. */
  GC_FREE(NULL);

  /* Test allocating and freeing a small object. */
  p = GC_MALLOC(100);
  CHECK_OUT_OF_MEMORY(p);
  GC_FREE(p);
}

static void
test_debug_freezero(void)
{
  char *cp;
  int i;

  /* Test freeing `NULL` with clear - should not crash. */
  GC_FREEZERO(NULL, 0);

  /* Test allocating and freeing with clear. */
  cp = (char *)GC_MALLOC(100);
  CHECK_OUT_OF_MEMORY(cp);

  /* Fill with non-zero data. */
  for (i = 0; i < 100; i++)
    cp[i] = (char)i;

  GC_FREEZERO(cp, 100);
}

/* Test finalizer registration (it tests internal closure functionality). */
static void
test_finalizer_closure(void)
{
#ifndef GC_NO_FINALIZATION
  void *obj1, *obj2;
  GC_finalization_proc old_fn = 0;
  void *old_cd = NULL;
  void *test_data = (void *)(GC_uintptr_t)0x1234;

  /* Test registering finalizer on valid objects. */
  obj1 = GC_MALLOC(100);
  CHECK_OUT_OF_MEMORY(obj1);

  obj2 = GC_MALLOC(50);
  CHECK_OUT_OF_MEMORY(obj2);

  /* Reset the finalizer state. */
  finalizer_called = 0;
  finalizer_obj = NULL;

  /* This tests the internal `GC_make_closure` functionality. */
  GC_REGISTER_FINALIZER(obj1, test_finalizer, NULL, NULL, NULL);
  GC_REGISTER_FINALIZER(obj2, test_finalizer, test_data, NULL, NULL);

  /* Test that we can retrieve the old values. */
  GC_REGISTER_FINALIZER(obj2, NULL, NULL, &old_fn, &old_cd);
  if (!GC_get_find_leak()) {
    TEST_ASSERT(old_fn == test_finalizer);
    TEST_ASSERT(old_cd == test_data);
  }
#endif
}

/* Test finalizer registration and invocation indirectly. */
static void
test_finalizer_indirect(void)
{
#ifndef GC_NO_FINALIZATION
  void *obj = GC_MALLOC(100);

  CHECK_OUT_OF_MEMORY(obj);
  /* This tests the internal `GC_debug_invoke_finalizer` functionality. */
  GC_REGISTER_FINALIZER(obj, test_finalizer, (void *)(GC_uintptr_t)0x1111,
                        NULL, NULL);
#endif
}

static void
test_store_old(void)
{
#ifndef GC_NO_FINALIZATION
  void *obj1, *obj2;
  GC_finalization_proc old_fn = 0;
  void *old_cd = GC_get_find_leak() ? NULL : &obj2;

  /* Test registering finalizer on valid object. */
  obj1 = GC_MALLOC(100);
  CHECK_OUT_OF_MEMORY(obj1);

  /* Register first finalizer. */
  GC_REGISTER_FINALIZER(obj1, test_finalizer, NULL, NULL, NULL);

  /* Register second finalizer, should get old one. */
  GC_REGISTER_FINALIZER(obj1, NULL, NULL, &old_fn, &old_cd);

  TEST_ASSERT(old_fn == test_finalizer || GC_get_find_leak());
  TEST_ASSERT(NULL == old_cd);

  /* Test with a non-debug object - should not crash. */
  obj2 = GC_MALLOC(50);
  CHECK_OUT_OF_MEMORY(obj2);

  GC_REGISTER_FINALIZER(obj2, test_finalizer, (void *)(GC_uintptr_t)0x5555,
                        &old_fn, &old_cd);
  TEST_ASSERT(0 == old_fn);
  TEST_ASSERT(NULL == old_cd);
#endif
}

static void
test_debug_register_finalizer(void)
{
#ifndef GC_NO_FINALIZATION
  void *obj = GC_MALLOC(100);
  GC_finalization_proc old_fn = 0;
  void *old_cd = NULL;

  CHECK_OUT_OF_MEMORY(obj);
  /* Register finalizer. */
  GC_REGISTER_FINALIZER(obj, test_finalizer, (void *)(GC_uintptr_t)0x1234,
                        NULL, NULL);

  /* Register `NULL` finalizer to remove it and get old values. */
  GC_REGISTER_FINALIZER(obj, NULL, NULL, &old_fn, &old_cd);

  if (!GC_get_find_leak()) {
    TEST_ASSERT(old_fn == test_finalizer);
    TEST_ASSERT(old_cd == (void *)(GC_uintptr_t)0x1234);
  }
#endif
}

/* Test other debug finalizer registration functions. */
static void
test_debug_register_finalizer_variants(void)
{
#ifndef GC_NO_FINALIZATION
  void *obj = GC_MALLOC(50);
  GC_finalization_proc old_fn = 0;
  void *old_cd = NULL;
  int is_java_mode;

  CHECK_OUT_OF_MEMORY(obj);
  /* Test ignore_self variant. */
  GC_REGISTER_FINALIZER_IGNORE_SELF(obj, test_finalizer,
                                    (void *)(GC_uintptr_t)0x2345, NULL, NULL);
  GC_REGISTER_FINALIZER_IGNORE_SELF(obj, NULL, NULL, &old_fn, &old_cd);
  if (GC_get_find_leak())
    return;

  TEST_ASSERT(old_fn == test_finalizer);
  TEST_ASSERT(old_cd == (void *)0x2345);

  /* Test no_order variant. */
  GC_REGISTER_FINALIZER_NO_ORDER(obj, test_finalizer,
                                 (void *)(GC_uintptr_t)0x3456, NULL, NULL);
  GC_REGISTER_FINALIZER_NO_ORDER(obj, NULL, NULL, &old_fn, &old_cd);
  TEST_ASSERT(old_fn == test_finalizer);
  TEST_ASSERT(old_cd == (void *)0x3456);

  /* Test unreachable variant (if supported). */
  is_java_mode = GC_get_java_finalization();
  GC_set_java_finalization(1);
  GC_REGISTER_FINALIZER_UNREACHABLE(obj, test_finalizer,
                                    (void *)(GC_uintptr_t)0x4567, NULL, NULL);
  GC_REGISTER_FINALIZER_UNREACHABLE(obj, NULL, NULL, &old_fn, &old_cd);
  TEST_ASSERT(old_fn == test_finalizer);
  TEST_ASSERT(old_cd == (void *)0x4567);
  GC_set_java_finalization(is_java_mode); /*< restore */
#endif
}

#ifdef GC_GCJ_SUPPORT
static struct GC_ms_entry *GC_CALLBACK
dummy_gcj_mark_proc(GC_word *addr, struct GC_ms_entry *mark_stack_top,
                    struct GC_ms_entry *mark_stack_limit, GC_word env)
{
  (void)addr;
  (void)mark_stack_limit;
  (void)env;
  return mark_stack_top;
}
#endif

static void
test_debug_gcj_malloc(void)
{
#ifdef GC_GCJ_SUPPORT
  const void *vtable_ptr = (const void *)(GC_uintptr_t)0xdeadbeef;
  int i;

  GC_init_gcj_malloc_mp(0U, dummy_gcj_mark_proc, GC_GCJ_MARK_DESCR_OFFSET);

  for (i = 0; i < 100; i++) {
    const void *obj = GC_GCJ_MALLOC(100 + i, vtable_ptr);

    TEST_ASSERT(obj != NULL);
  }
#endif
}

static void
test_debug_register_displacement(void)
{
  /* This should not crash and should register the displacement properly. */
  GC_REGISTER_DISPLACEMENT(0);
  GC_REGISTER_DISPLACEMENT(sizeof(void *));
  GC_REGISTER_DISPLACEMENT(16);
}

/* Test that finalizers are actually called. */
static void
test_finalizer_execution(void)
{
#ifndef GC_NO_FINALIZATION
  int i;

  /* Reset finalizer state. */
  finalizer_called = 0;
  finalizer_obj = NULL;

  for (i = 0; i < 10; i++) {
    /* Allocate object and register finalizer. */
    void *obj = GC_MALLOC(100);

    CHECK_OUT_OF_MEMORY(obj);
    GC_REGISTER_FINALIZER(obj, test_finalizer, (void *)(GC_uintptr_t)0x7777,
                          NULL, NULL);

    /* Force collection to trigger the finalizer. */
    GC_gcollect();
    GC_invoke_finalizers();
  }

  if (!GC_get_find_leak()) {
    TEST_ASSERT(finalizer_called > 0);
    TEST_ASSERT(finalizer_obj == (void *)(GC_uintptr_t)0x7777);
  }
#endif
}

/* Root storage and callback counters used by the pointer checks below. */
static int test_static_root;
static void *test_roots[32];
static int same_obj_failures, displacement_failures, visibility_failures;

/* Record diagnostics reported by `GC_same_obj()`. */
static void GC_CALLBACK
test_same_obj_print(void *p, void *q)
{
  (void)p;
  (void)q;
  same_obj_failures++;
}

/* Record invalid displacement diagnostics. */
static void GC_CALLBACK
test_displacement_print(void *p)
{
  (void)p;
  displacement_failures++;
}

/* Record pointer visibility diagnostics. */
static void GC_CALLBACK
test_visibility_print(void *p)
{
  (void)p;
  visibility_failures++;
}

/* A no-op mark procedure for a custom object kind. */
static struct GC_ms_entry *GC_CALLBACK
test_mark_proc(GC_word *addr, struct GC_ms_entry *mark_stack_top,
               struct GC_ms_entry *mark_stack_limit, GC_word env)
{
  (void)addr;
  (void)mark_stack_limit;
  (void)env;
  return mark_stack_top;
}

/* Test root management, pointer checks, and custom object visibility. */
static void
test_pointer_checks(void)
{
  GC_same_obj_print_proc_t old_same_obj = GC_get_same_obj_print_proc();
  GC_valid_ptr_print_proc_t old_displacement
      = GC_get_is_valid_displacement_print_proc();
  GC_valid_ptr_print_proc_t old_visibility = GC_get_is_visible_print_proc();
  int old_interior = GC_get_all_interior_pointers();
  void *small1 = GC_malloc(103);
  void *small2 = GC_malloc(107);
  size_t large_size = 3 * GC_get_hblk_size();
  char *large = (char *)GC_malloc(large_size);
  char *ptr;
  int dummy;
  unsigned proc_index;
  unsigned proc_kind;
  void *proc_obj;
  GC_word typed_bm[1] = { 5 };
  GC_descr typed_d = GC_make_descriptor(typed_bm, 3);
  char *typed = (char *)GC_malloc_explicitly_typed(
      (GC_WORDSZ + 2) * sizeof(void *), typed_d);

  CHECK_OUT_OF_MEMORY(typed);
  CHECK_OUT_OF_MEMORY(small1);
  CHECK_OUT_OF_MEMORY(small2);
  CHECK_OUT_OF_MEMORY(large);
  GC_set_same_obj_print_proc(test_same_obj_print);
  GC_set_is_valid_displacement_print_proc(test_displacement_print);
  GC_set_is_visible_print_proc(test_visibility_print);

  /* Exercise overlapping root ranges and nested or empty exclusion ranges. */
  test_roots[0] = small1;
#ifndef NO_DEBUGGING
  (void)GC_is_tmp_root(test_roots);
  GC_add_roots(test_roots, test_roots + 4);
  (void)GC_is_tmp_root(test_roots);
  GC_add_roots(test_roots, test_roots + 4);
  GC_add_roots(test_roots, test_roots + 32);
  (void)GC_is_tmp_root(test_roots);
  (void)GC_is_tmp_root(&dummy);
  (void)GC_is_tmp_root(&test_static_root);
  (void)GC_is_tmp_root(test_roots);
#endif
  GC_add_roots((char *)test_roots + 1, (char *)test_roots + 2);
  GC_remove_roots((char *)test_roots + 1, (char *)test_roots + 2);
  GC_exclude_static_roots(test_roots, test_roots);
  GC_exclude_static_roots(test_roots + 24, test_roots + 32);
  GC_exclude_static_roots(test_roots + 20, test_roots + 22);
  GC_exclude_static_roots(test_roots + 16, test_roots + 18);
  GC_exclude_static_roots(test_roots + 14, test_roots + 16);
  GC_gcollect();
  GC_remove_roots(test_roots, test_roots + 32);

  /* Compare distinct objects and different offsets within the same object. */
#ifdef CPPCHECK
  dummy = 0;
#endif
  TEST_ASSERT(GC_same_obj(&dummy, &dummy) == &dummy);
  (void)GC_same_obj(&dummy, small1);
  (void)GC_same_obj(small1, &dummy);
  (void)GC_same_obj(small1, small2);
  (void)GC_same_obj((char *)small1 + 1, (char *)small1 + 2);
  (void)GC_same_obj(large + GC_get_hblk_size(), large + 1);
  (void)GC_same_obj(large + GC_get_hblk_size(), &dummy);
  GC_push_conditional(large, large, 0);
  GC_push_conditional(large, large + large_size, 0);
  GC_push_conditional(large, large + large_size, 1);
  TEST_ASSERT(same_obj_failures >= 4);

  TEST_ASSERT(GC_is_valid_displacement(NULL) == NULL);
  TEST_ASSERT(GC_is_valid_displacement(&dummy) == &dummy);
  TEST_ASSERT(GC_is_valid_displacement(small1) == small1);
  (void)GC_is_valid_displacement((char *)small1 + 1);
  (void)GC_is_valid_displacement(large + GC_get_hblk_size());
  GC_set_all_interior_pointers(0);
  (void)GC_is_valid_displacement(large + GC_get_hblk_size());
  GC_set_all_interior_pointers(old_interior);
  TEST_ASSERT(displacement_failures >= 1);

  /* Check static, normal, typed, and pointer-free object visibility. */
  TEST_ASSERT(GC_is_visible(&dummy) == &dummy);
  TEST_ASSERT(GC_is_visible(&test_static_root) == &test_static_root);
  TEST_ASSERT(GC_is_visible(small1) == small1);
  TEST_ASSERT(GC_is_visible((char *)small1 + 1) == (char *)small1 + 1);
  TEST_ASSERT(GC_is_visible(typed) == typed);
  TEST_ASSERT(GC_is_visible(typed + 2 * sizeof(void *))
              == typed + 2 * sizeof(void *));
  (void)GC_is_visible(typed + sizeof(void *));
  (void)GC_is_visible(typed + GC_WORDSZ * sizeof(void *));
  (void)GC_is_visible(GC_malloc_atomic(109));
  TEST_ASSERT(visibility_failures >= 1);

  /* Ensure objects with a custom mark procedure are accepted too. */
  proc_index = GC_new_proc(test_mark_proc);
  proc_kind
      = GC_new_kind(GC_new_free_list(), GC_MAKE_PROC(proc_index, 0), 0, 1);
  proc_obj = GC_generic_malloc(113, (int)proc_kind);
  CHECK_OUT_OF_MEMORY(proc_obj);
  TEST_ASSERT(GC_is_visible(proc_obj) == proc_obj);

  /* Verify `GC_pre_incr()` and `GC_post_incr()` return the updated pointer. */
  ptr = (char *)small1;
  TEST_ASSERT(GC_pre_incr((void **)&ptr, 1) == (char *)small1 + 1);
  TEST_ASSERT(GC_post_incr((void **)&ptr, -1) == (char *)small1 + 1);
  TEST_ASSERT(ptr == (char *)small1);

  /* Run a collection, restore the diagnostic callbacks, and dump the free
   * lists after freeing a small object. */
  GC_gcollect();
  GC_set_same_obj_print_proc(old_same_obj);
  GC_set_is_valid_displacement_print_proc(old_displacement);
  GC_set_is_visible_print_proc(old_visibility);
  {
    void *tiny = GC_malloc(1);

    CHECK_OUT_OF_MEMORY(tiny);
    GC_free(tiny);
#if !defined(NO_DEBUGGING) && defined(TEST_COVERAGE)
    GC_print_free_list(GC_I_NORMAL, 1);
#endif
  }
  GC_free(small1);
  GC_free(small2);
  GC_free(large);
}

/* Reallocate an object while preserving its debug allocation kind. */
static void
test_debug_realloc_variant(void *obj)
{
  const void *copy;
  int kind;
  size_t size;

  kind = GC_get_kind_and_size(obj, &size);
  TEST_ASSERT(kind >= 0);
  copy = GC_GENERIC_OR_SPECIAL_MALLOC(37, kind);
  CHECK_OUT_OF_MEMORY(copy);

  obj = GC_REALLOC(obj, size + 19);
  CHECK_OUT_OF_MEMORY(obj);
  obj = GC_REALLOCF(obj, size + 31);
  CHECK_OUT_OF_MEMORY(obj);
  GC_FREE(obj);
}

/* Test debug allocation, reallocation, and string helper variants. */
static void
test_debug_allocation_variants(void)
{
  void *objects[5];
  unsigned custom_kind;
  int i;
  char *str;
  void *obj;

  /* Cover normal, atomic, ignore-off-page, and custom-kind allocations. */
  objects[0] = GC_MALLOC(0);
  objects[1] = GC_MALLOC_ATOMIC(41);
  objects[2] = GC_MALLOC_IGNORE_OFF_PAGE(5000);
  objects[3] = GC_MALLOC_ATOMIC_IGNORE_OFF_PAGE(5000);
  custom_kind = GC_new_kind(GC_new_free_list(), GC_DS_LENGTH, 1, 1);
  objects[4] = GC_GENERIC_MALLOC(43, (int)custom_kind);
  for (i = 0; i < 5; ++i)
    CHECK_OUT_OF_MEMORY(objects[i]);
  for (i = 0; i < 5; ++i) {
    test_debug_realloc_variant(objects[i]);
  }
  obj = GC_MALLOC_UNCOLLECTABLE(47);
  CHECK_OUT_OF_MEMORY(obj);
  test_debug_realloc_variant(obj);
#ifdef GC_ATOMIC_UNCOLLECTABLE
  obj = GC_MALLOC_ATOMIC_UNCOLLECTABLE(53);
  CHECK_OUT_OF_MEMORY(obj);
  test_debug_realloc_variant(obj);
#endif

  obj = GC_REALLOC(NULL, 59);
  CHECK_OUT_OF_MEMORY(obj);
  obj = GC_REALLOC(obj, 0);
  TEST_ASSERT(NULL == obj);

  /* Verify debug string duplication and its boundary cases. */
  str = GC_STRDUP("debug");
  CHECK_OUT_OF_MEMORY(str);
  TEST_ASSERT(strcmp(str, "debug") == 0);
  GC_FREE(str);
  str = GC_STRNDUP("debugging", 5);
  CHECK_OUT_OF_MEMORY(str);
  TEST_ASSERT(strcmp(str, "debug") == 0);
  GC_FREEZERO(str, 6);
  str = GC_STRDUP(NULL);
  TEST_ASSERT(NULL == str);

  obj = GC_MALLOC(79);
  CHECK_OUT_OF_MEMORY(obj);
  GC_PTR_STORE_AND_DIRTY(obj, obj);
  GC_END_STUBBORN_CHANGE(obj);
  GC_FREE(obj);
  GC_FREE(NULL);
  GC_FREEZERO(NULL, 100);
}

/* Test non-debug reallocation, profiling queries, and large allocations. */
static void
test_nondebug_realloc_variants(void)
{
  size_t hblk_size = GC_get_hblk_size();
  void *obj = GC_realloc(NULL, 37);
  void *many_result;
  GC_word heap_size = 0;
  GC_word free_bytes = 0;
  GC_word unmapped_bytes = 0;
  GC_word bytes_since_gc = 0;
  GC_word total_bytes = 0;
  struct GC_prof_stats_s stats;
  union {
    struct GC_prof_stats_s stats;
    unsigned char extra[sizeof(struct GC_prof_stats_s) + 8];
  } large_stats;
  /*
   * A short (smaller than `struct GC_prof_stats_s`) buffer but properly
   * aligned one, to test the handling of a truncated `stats_sz` value.
   */
  union {
    char b[sizeof(struct GC_prof_stats_s) - 1];
    struct GC_prof_stats_s stats; /*< for alignment only */
  } small_stats;
  int generic_kind = (int)GC_new_kind(GC_new_free_list(), GC_DS_LENGTH, 1, 1);

  /* Check heap and profiling queries with short and oversized buffers. */
  GC_get_heap_usage_safe(&heap_size, &free_bytes, &unmapped_bytes,
                         &bytes_since_gc, &total_bytes);
  TEST_ASSERT(heap_size > 0);
  TEST_ASSERT(GC_get_prof_stats(&stats, sizeof(stats)) == sizeof(stats));
  TEST_ASSERT(GC_get_prof_stats((struct GC_prof_stats_s *)&large_stats,
                                sizeof(large_stats))
              == sizeof(stats));
  TEST_ASSERT(large_stats.extra[sizeof(stats)] == 0xff);
  TEST_ASSERT(GC_get_prof_stats((struct GC_prof_stats_s *)small_stats.b,
                                sizeof(small_stats.b))
              == sizeof(small_stats.b));
  TEST_ASSERT(GC_get_prof_stats((struct GC_prof_stats_s *)small_stats.b, 0)
              == 0);
#ifdef CPPCHECK
  GC_noop1_ptr(&large_stats.stats);
  GC_noop1_ptr(&small_stats.stats);
#endif
#ifdef GC_THREADS
  TEST_ASSERT(GC_get_prof_stats_unsafe((struct GC_prof_stats_s *)&large_stats,
                                       sizeof(large_stats))
              == sizeof(stats));
  TEST_ASSERT(GC_get_prof_stats_unsafe((struct GC_prof_stats_s *)small_stats.b,
                                       sizeof(small_stats.b))
              == sizeof(small_stats.b));
#endif

  CHECK_OUT_OF_MEMORY(obj);
  obj = GC_realloc(obj, 0);
  TEST_ASSERT(NULL == obj);

  obj = GC_malloc_ignore_off_page(2 * hblk_size);
  CHECK_OUT_OF_MEMORY(obj);
  obj = GC_realloc(obj, 2 * hblk_size + 16);
  CHECK_OUT_OF_MEMORY(obj);
  obj = GC_realloc(obj, hblk_size / 2);
  CHECK_OUT_OF_MEMORY(obj);
  GC_free(obj);

  obj = GC_malloc_uncollectable(2 * hblk_size);
  CHECK_OUT_OF_MEMORY(obj);
  obj = GC_realloc(obj, 3 * hblk_size);
  CHECK_OUT_OF_MEMORY(obj);
  GC_free(obj);

  GC_generic_malloc_many(2 * hblk_size, GC_I_NORMAL, &many_result);
  CHECK_OUT_OF_MEMORY(many_result);
  GC_free(many_result);

  obj = GC_generic_or_special_malloc(37, generic_kind);
  CHECK_OUT_OF_MEMORY(obj);
  GC_free(obj);
  obj = GC_malloc(16);
  CHECK_OUT_OF_MEMORY(obj);
}

#ifndef GC_NO_FINALIZATION
/* Dispatch to each public finalizer-registration macro variant. */
static void
register_finalizer_variant(int variant, void *obj, GC_finalization_proc fn,
                           void *cd, GC_finalization_proc *old_fn,
                           void **old_cd)
{
  switch (variant) {
  case 0:
    GC_REGISTER_FINALIZER(obj, fn, cd, old_fn, old_cd);
    break;
  case 1:
    GC_REGISTER_FINALIZER_NO_ORDER(obj, fn, cd, old_fn, old_cd);
    break;
  case 2:
    GC_REGISTER_FINALIZER_UNREACHABLE(obj, fn, cd, old_fn, old_cd);
    break;
  default:
    GC_REGISTER_FINALIZER_IGNORE_SELF(obj, fn, cd, old_fn, old_cd);
    break;
  }
}

/* Same but non-debug. */
static void
register_finalizer_variant_nondebug(int variant, void *obj,
                                    GC_finalization_proc fn, void *cd,
                                    GC_finalization_proc *old_fn,
                                    void **old_cd)
{
  switch (variant) {
  case 0:
    GC_register_finalizer(obj, fn, cd, old_fn, old_cd);
    break;
  case 1:
    GC_register_finalizer_no_order(obj, fn, cd, old_fn, old_cd);
    break;
  case 2:
    GC_register_finalizer_unreachable(obj, fn, cd, old_fn, old_cd);
    break;
  default:
    GC_register_finalizer_ignore_self(obj, fn, cd, old_fn, old_cd);
    break;
  }
}

/* Return different toggle-reference states based on the object address. */
static GC_ToggleRefStatus GC_CALLBACK
test_toggleref(void *obj)
{
  TEST_ASSERT(obj != NULL);
  switch (((GC_uintptr_t)obj >> 4) & 3) {
  case 0:
    return GC_TOGGLE_REF_STRONG;
  case 1:
    return GC_TOGGLE_REF_WEAK;
  default:
#  ifdef CPPCHECK
    GC_noop1_ptr(obj);
#  endif
    return GC_TOGGLE_REF_DROP;
  }
}

/* Drop every toggle reference to exercise the cleanup path. */
static GC_ToggleRefStatus GC_CALLBACK
test_toggleref_drop(void *obj)
{
  TEST_ASSERT(obj != NULL);
#  ifdef CPPCHECK
  GC_noop1_ptr(obj);
#  endif
  return GC_TOGGLE_REF_DROP;
}

/* Test finalizer registration variants and toggle-reference handling. */
static void
test_debug_finalizer_variants(void)
{
  void *objects[4];
  GC_finalization_proc old_fn;
  void *old_cd;
  void *plain;
  int dummy;
  int i;
  int is_java_mode;

  /* The unreachable variant requires java finalization mode. */
  is_java_mode = GC_get_java_finalization();
  GC_set_java_finalization(1);

  /* Check new, duplicate, and non-heap-object finalizer registrations. */
  for (i = 0; i < 4; ++i) {
    objects[i] = GC_MALLOC(83 + (size_t)i);
    CHECK_OUT_OF_MEMORY(objects[i]);
    old_fn = test_finalizer;
    old_cd = &dummy;
    register_finalizer_variant(i, objects[i], test_finalizer,
                               &finalizer_called, &old_fn, &old_cd);
    if (!GC_get_find_leak()) {
      TEST_ASSERT(0 == old_fn);
      TEST_ASSERT(NULL == old_cd);
    }
    register_finalizer_variant(i, objects[i], test_finalizer,
                               &finalizer_called, &old_fn, &old_cd);
    if (!GC_get_find_leak()) {
      TEST_ASSERT(old_fn == test_finalizer);
      TEST_ASSERT(old_cd == &finalizer_called);
    }

    old_fn = test_finalizer;
    old_cd = &dummy;
    register_finalizer_variant(i, &dummy, test_finalizer, NULL, &old_fn,
                               &old_cd);
    TEST_ASSERT(0 == old_fn);
    TEST_ASSERT(NULL == old_cd);
  }
  GC_finalize_all();

  /* Cover finalizer removal and reallocation of a non-debug object. */
  plain = GC_malloc(89);
  CHECK_OUT_OF_MEMORY(plain);
  for (i = 0; i < 4; ++i) {
    register_finalizer_variant_nondebug(i, plain, NULL, NULL, &old_fn,
                                        &old_cd);
  }
  plain = GC_realloc(plain, 97);
  CHECK_OUT_OF_MEMORY(plain);
  GC_free(plain);
  GC_set_java_finalization(is_java_mode); /*< restore */

#  ifndef GC_TOGGLE_REFS_NOT_NEEDED
  {
    GC_toggleref_func old_toggleref = GC_get_toggleref_func();
    void *toggle_objects[40];
    int j;

    /* Exercise strong, weak, and dropped toggle references. */
    GC_set_toggleref_func(test_toggleref);
    for (j = 0; j < 40; ++j) {
      toggle_objects[j] = GC_MALLOC(103 + (size_t)j);
      CHECK_OUT_OF_MEMORY(toggle_objects[j]);
      TEST_ASSERT(GC_TOGGLEREF_ADD(toggle_objects[j], j % 3 == 0)
                  != GC_NO_MEMORY);
    }
    GC_gcollect();
    GC_gcollect();
    GC_set_toggleref_func(test_toggleref_drop);
    GC_gcollect();
    GC_set_toggleref_func(old_toggleref);
  }
#  endif
}
#endif /* !GC_NO_FINALIZATION */

int
main(void)
{
  int j;

  if (!GC_is_init_called()) {
    /*
     * Clear exclusions now as doing this after the initialization could also
     * remove the collector-internal ones.
     */
    GC_clear_exclusion_table();
  }
  /* Exercise free-list printing and root registration before `GC_INIT()`. */
#if !defined(NO_DEBUGGING) && defined(TEST_COVERAGE)
  GC_print_free_list(GC_I_NORMAL, 1);
#endif
  GC_add_roots(&test_static_root, &test_static_root + 1);

  GC_INIT();

  /* Run API-specific checks before the repeated debug tests below. */
  test_debug_allocation_variants();
  test_nondebug_realloc_variants();
#ifndef GC_NO_FINALIZATION
  test_debug_finalizer_variants();
#endif
  test_pointer_checks();
  if (GC_get_find_leak())
    printf("This test program is not designed for leak detection mode\n");

  for (j = 0; j <= NTHREADS; j++) {
    test_debug_free();
    test_debug_freezero();
    test_finalizer_closure();
    test_finalizer_indirect();
    test_store_old();
    test_debug_register_finalizer();
    test_debug_register_finalizer_variants();
    test_debug_gcj_malloc();
    test_debug_register_displacement();
    test_finalizer_execution();
    if (GC_get_find_leak())
      break; /*< to minimize printed list of leaked objects */
  }
  printf("SUCCEEDED\n");
  return 0;
}
