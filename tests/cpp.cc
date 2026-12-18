/*
 * Copyright (c) 1994 by Xerox Corporation.  All rights reserved.
 *
 * THIS MATERIAL IS PROVIDED AS IS, WITH ABSOLUTELY NO WARRANTY EXPRESSED
 * OR IMPLIED.  ANY USE IS AT YOUR OWN RISK.
 *
 * Permission is hereby granted to use or copy this program
 * for any purpose, provided the above notices are retained on all copies.
 * Permission to modify the code and to distribute modified code is granted,
 * provided the above notices are retained, and a notice that the code was
 * modified is included with the above copyright notice.
 */

// This program tries to test the specific C++ functionality provided by
// `gc_cpp.h` file that is not tested by the more general test routines
// of the collector.

#ifdef HAVE_CONFIG_H
#  include "config.h"
#endif

#undef GC_BUILD

#ifndef GC_INCLUDE_NEW
// To test the no-throw `new` and `delete` operators.
#  define GC_INCLUDE_NEW
#endif
#define GC_DONT_INCL_WINDOWS_H
#include "gc_cpp.h"

#include <stdlib.h>
#include <string.h>

#define GC_NAMESPACE_ALLOCATOR
#include "gc/gc_allocator.h"
using boehmgc::gc_allocator;
using boehmgc::gc_allocator_ignore_off_page;
using boehmgc::traceable_allocator;

#include "private/gcconfig.h"

#ifndef GC_API_PRIV
#  define GC_API_PRIV GC_API
#endif
extern "C" {
// Use the collector private output to reach the same log file.
// Do not include `gc_priv.h` file, since that may include Windows
// system header files that do not take kindly to this context.
GC_API_PRIV void GC_printf(const char *format, ...);
}

#ifdef MSWIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN 1
#  endif
#  define NOSERVICE
#  include <windows.h>
#endif

#ifdef GC_NAME_CONFLICT
#  define USE_GC GC_NS_QUALIFY(UseGC)
struct foo *GC;
#else
#  define USE_GC GC_NS_QUALIFY(GC)
#endif

#if __cplusplus >= 201103L
#  define GC_OVERRIDE override
#else
#  define GC_OVERRIDE /*< empty */
#endif

#define TEST_ASSERT(e)                                                   \
  if (!(e)) {                                                            \
    GC_printf("Assertion failure: %s:%d, %s\n", __FILE__, __LINE__, #e); \
    exit(1);                                                             \
  }

#if defined(__powerpc64__) && !defined(__clang__) && GC_GNUC_PREREQ(10, 0)
// Suppress "layout of aggregates ... has changed" GCC note.
#  define A_I_TYPE short
#else
#  define A_I_TYPE int
#endif

#define LARGE_CPP_ITER_CNT 1000000

// An uncollectible class.
class A
{
public:
  GC_ATTR_EXPLICIT
  A(int iArg) : i(static_cast<A_I_TYPE>(iArg)) {}

  void
  Test(int iArg)
  {
    TEST_ASSERT(i == iArg);
  }

  virtual ~A() {}

  A_I_TYPE i;
};

// A collectible class.
class B : public GC_NS_QUALIFY(gc), public A
{
public:
  GC_ATTR_EXPLICIT
  B(int j) : A(j) {}

  virtual ~B() GC_OVERRIDE { TEST_ASSERT(deleting); }

  static void
  Deleting(int on)
  {
    deleting = on;
  }

  static int deleting;
};

int B::deleting = 0;

#define C_INIT_LEFT_RIGHT(arg_l, arg_r) \
  {                                     \
    C *l = new C(arg_l);                \
    C *r = new C(arg_r);                \
    left = l;                           \
    right = r;                          \
    if (GC_is_heap_ptr(this)) {         \
      GC_END_STUBBORN_CHANGE(this);     \
      GC_reachable_here(l);             \
      GC_reachable_here(r);             \
    }                                   \
  }

// A collectible class with cleanup and virtual multiple inheritance.
class C : public GC_NS_QUALIFY(gc_cleanup), public A
{
public:
#ifdef CPPCHECK
  // The class uses dynamic memory/resource allocation, so provide both
  // a copy constructor and an assignment operator.
  C(const C &c) : A(c.i), level(c.level), left(0), right(0)
  {
    if (level > 0)
      C_INIT_LEFT_RIGHT(*c.left, *c.right);
  }

  C &
  operator=(const C &c)
  {
    if (this != &c) {
      delete left;
      delete right;
      i = c.i;
      level = c.level;
      left = 0;
      right = 0;
      if (level > 0)
        C_INIT_LEFT_RIGHT(*c.left, *c.right);
    }
    return *this;
  }
#endif

  GC_ATTR_EXPLICIT
  C(int levelArg) : A(levelArg), level(levelArg)
  {
    nAllocated++;
    if (level > 0) {
      C_INIT_LEFT_RIGHT(level - 1, level - 1);
    } else {
      left = right = 0;
    }
  }

  ~C() GC_OVERRIDE
  {
    this->A::Test(level);
    nFreed++;
    TEST_ASSERT(level == 0
                    ? left == 0 && right == 0
                    : level == left->level + 1 && level == right->level + 1);
    left = right = 0;
    level = -32456;
  }

  static void
  Test()
  {
    if (GC_is_incremental_mode()) {
      // Explicit garbage collections might be needed to reach the expected
      // number of the finalized objects.  Finalization of a tree of objects
      // could require several cycles because the finalizer clears the links
      // to the child objects.
      int i;
      for (i = 0; i < 3 && nFreed < (nAllocated / 5) * 4; i++)
        GC_gcollect();
    }
    TEST_ASSERT(nFreed <= nAllocated);
#ifndef GC_NO_FINALIZATION
    TEST_ASSERT(nFreed >= (nAllocated / 5) * 4 || GC_get_find_leak());
#endif
  }

  static int nFreed;
  static int nAllocated;

  int level;
  C *left;
  C *right;
};

int C::nFreed = 0;
int C::nAllocated = 0;

// A collectible class with a static member function to be used as
// an explicit cleanup function supplied to operator `::new`.
class D : public GC_NS_QUALIFY(gc)
{
public:
  GC_ATTR_EXPLICIT
  D(int iArg) : i(iArg) { nAllocated++; }

  static void
  CleanUp(void *obj, void *data)
  {
    const D *self = static_cast<D *>(obj);
    nFreed++;
    TEST_ASSERT(static_cast<GC_uintptr_t>(self->i)
                == reinterpret_cast<GC_uintptr_t>(data));
#ifdef CPPCHECK
    GC_noop1_ptr(data);
#endif
  }

  static void
  Test()
  {
#ifndef GC_NO_FINALIZATION
    TEST_ASSERT(nFreed >= (nAllocated / 5) * 4 || GC_get_find_leak());
#endif
  }

  static int nFreed;
  static int nAllocated;

  int i;
};

int D::nFreed = 0;
int D::nAllocated = 0;

// A collectible class with cleanup for use by `F`.
class E : public GC_NS_QUALIFY(gc_cleanup)
{
public:
  E() { nAllocated++; }
  ~E() GC_OVERRIDE { nFreed++; }

  static int nFreed;
  static int nAllocated;
};

int E::nFreed = 0;
int E::nAllocated = 0;

// A collectible class with cleanup, a base with cleanup, and
// a member with cleanup.
class F : public E
{
public:
  F() { nAllocatedF++; }

  ~F() GC_OVERRIDE { nFreedF++; }

  static void
  Test()
  {
#ifndef GC_NO_FINALIZATION
    TEST_ASSERT(nFreedF >= (nAllocatedF / 5) * 4 || GC_get_find_leak());
#endif
    TEST_ASSERT(2 * nFreedF == nFreed);
  }

  static int nFreedF;
  static int nAllocatedF;

  E e;
};

int F::nFreedF = 0;
int F::nAllocatedF = 0;

GC_uintptr_t
Disguise(void *p)
{
#ifdef CPPCHECK
  GC_noop1_ptr(p);
#endif
  return GC_HIDE_NZ_POINTER(p);
}

void *
Undisguise(GC_uintptr_t v)
{
  return GC_REVEAL_NZ_POINTER(v);
}

// Note: `delete p` should invoke `GC_FREE()`.
#define GC_CHECKED_DELETE(p)                                  \
  {                                                           \
    size_t freed_before = GC_get_expl_freed_bytes_since_gc(); \
    delete p;                                                 \
    size_t freed_after = GC_get_expl_freed_bytes_since_gc();  \
    TEST_ASSERT(freed_before != freed_after);                 \
  }

static void
TestOperators()
{
  void *p = ::operator new(23);
  ::operator delete(p);

  p = ::operator new[](29);
  ::operator delete[](p);

#if defined(GC_OPERATOR_SIZED_DELETE) && defined(GC_INLINE_STD_NEW)
  // Test the global sized `operator delete` and `operator delete[]`;
  // the latter ones are provided inline (by `gc_cpp.h` file) only if
  // `GC_INLINE_STD_NEW` macro is defined, otherwise the client uses the
  // platform runtime ones (which are not GC-aware), and the latter ones
  // might be not even declared.
  p = ::operator new(31);
  ::operator delete(p, static_cast<GC_SIZE_T>(31));
  p = ::operator new[](37);
  ::operator delete[](p, static_cast<GC_SIZE_T>(37));
#endif

#ifdef GC_OPERATOR_SIZED_DELETE
  // Test the sized `operator delete` provided by `gc_cpp.h` file.
  p = GC_NS_QUALIFY(gc)::operator new(61);
  GC_NS_QUALIFY(gc)::operator delete(p, static_cast<GC_SIZE_T>(61));
#endif

#if defined(GC_INLINE_STD_NEW) && defined(GC_OPERATOR_NEW_NOTHROW)
  // Test the no-throw `operator new` and `operator delete` global forms;
  // these are provided inline (by `gc_cpp.h` file) only if `GC_INLINE_STD_NEW`
  // macro is defined, otherwise the client uses the platform runtime ones
  // (which are not GC-aware).  Moreover, referencing them might force the
  // linker to use the `malloc`-based `operator new` and `operator delete`
  // implementations from the statically-linked runtime library (e.g., the
  // ASan runtime one) instead of the `gccpp` ones, thus causing incompatible
  // `alloc`/`free`.  Also, the no-throw forms are provided by `gc_cpp.h` file
  // only if `GC_OPERATOR_NEW_NOTHROW` macro is defined (e.g., not provided by
  // old compilers that lack the support of `std::nothrow`).
  p = ::operator new(41, std::nothrow);
  TEST_ASSERT(p != 0);
  ::operator delete(p, std::nothrow);
  p = ::operator new[](43, std::nothrow);
  TEST_ASSERT(p != 0);
  ::operator delete[](p, std::nothrow);
#endif

  p = GC_NS_QUALIFY(gc)::operator new(47, GC_NS_QUALIFY(PointerFreeGC));
#ifdef GC_PLACEMENT_DELETE
  GC_NS_QUALIFY(gc)::operator delete(p, GC_NS_QUALIFY(PointerFreeGC));
#else
  GC_NS_QUALIFY(gc)::operator delete(p);
#endif

#ifdef GC_ATOMIC_UNCOLLECTABLE
  p = GC_NS_QUALIFY(gc)::operator new(53, GC_NS_QUALIFY(PointerFreeNoGC));
#  ifdef GC_PLACEMENT_DELETE
  GC_NS_QUALIFY(gc)::operator delete(p, GC_NS_QUALIFY(PointerFreeNoGC));
#  else
  GC_NS_QUALIFY(gc)::operator delete(p);
#  endif

  // The trailing argument is explicitly cast to `void *` to avoid the
  // ambiguity with the MSVC debug-CRT prototype (which is visible even in
  // the release mode).
  p = ::operator new(59, GC_NS_QUALIFY(PointerFreeNoGC), 0, (void *)0);
#  ifdef GC_PLACEMENT_DELETE
  ::operator delete(p, GC_NS_QUALIFY(PointerFreeNoGC), 0, (void *)0);
#  else
  GC_FREE(p);
#  endif
#endif

  p = ::operator new(61, GC_NS_QUALIFY(PointerFreeGC), 0, (void *)0);
#ifdef GC_PLACEMENT_DELETE
  ::operator delete(p, GC_NS_QUALIFY(PointerFreeGC), 0, (void *)0);
#else
  GC_FREE(p);
#endif
}

#define N_TESTS 7

#if ((defined(MSWIN32) && !defined(__MINGW32__)) || defined(MSWINCE)) \
    && !defined(NO_WINMAIN_ENTRY)
#  ifndef _In_
#    define _In_
#  endif
#  ifndef _In_opt_
#    define _In_opt_
#  endif
int WINAPI
WinMain(_In_ HINSTANCE /* `instance` */, _In_opt_ HINSTANCE /* `prev` */,
        _In_ LPSTR cmd, _In_ int /* `cmdShow` */)
{
  int argc = 0;
  char *argv[3];

  if (cmd)
    for (argc = 1; argc < static_cast<int>(sizeof(argv) / sizeof(argv[0]));
         argc++) {
      // Parse the command-line string.  Non-reentrant `strtok()` is not used
      // to avoid complains of static analysis tools.  (And, `strtok_r()` is
      // not available on some platforms.)  The code is equivalent to:
      // `if (!(argv[argc] = strtok(argc == 1 ? cmd : 0, " \t"))) break;`.
      if (!cmd) {
        argv[argc] = 0;
        break;
      }
      for (; *cmd != '\0'; cmd++) {
        if (*cmd != ' ' && *cmd != '\t')
          break;
      }
      if ('\0' == *cmd) {
        argv[argc] = 0;
        break;
      }
      argv[argc] = cmd;
      while (*(++cmd) != '\0') {
        if (*cmd == ' ' || *cmd == '\t')
          break;
      }
      if (*cmd != '\0') {
        *(cmd++) = '\0';
      } else {
        cmd = 0;
      }
    }
#else
int
main(int argc, const char *argv[])
{
#endif

#ifdef NO_ALL_INTERIOR_POINTERS
  (void)argc;
  (void)argv;
  GC_printf("test skipped\n");
#else
  // This is needed due to C++ multiple inheritance used.
  GC_set_all_interior_pointers(1);

#  ifdef TEST_MANUAL_VDB
  GC_set_manual_vdb_allowed(1);
#  endif
#  ifdef TEST_MPROTECT_VDB_DISALLOWED
  GC_set_mprotect_vdb_allowed(0);
#  endif
#  ifndef CPPCHECK
  GC_INIT();
#  endif
#  ifndef NO_INCREMENTAL
  GC_enable_incremental();
#  endif
  if (GC_get_find_leak())
    GC_printf("This test program is not designed for leak detection mode\n");

  TestOperators();
  // Minimal testing of `address()`, `max_size()`, `construct()`.
  gc_allocator<int> alloc;
  gc_allocator_ignore_off_page<int> alloc_io;
  traceable_allocator<int> alloc_trace;
  TEST_ASSERT(alloc.max_size() > 100);
  TEST_ASSERT(alloc_io.max_size() > 100);
  TEST_ASSERT(alloc_trace.max_size() > 100);
  int *y = alloc.allocate(1);
  int *yi = alloc_io.allocate(1);
  (void)alloc.address(*y);
  (void)alloc_io.address(*yi);
#  if !defined(__DMC__)
  (void)alloc_trace.address(44);
#  endif
  alloc.construct(y, 29);
  alloc_io.construct(yi, 30);
  TEST_ASSERT(*y == 29);
  TEST_ASSERT(*yi == 30);

  int i, iters, n;
  int *x = alloc.allocate(1);
  const int *xio;
  xio = gc_allocator_ignore_off_page<int>().allocate(1);
  GC_reachable_here(xio);
  int **xptr = traceable_allocator<int *>().allocate(1);
  *x = 29;
  GC_PTR_STORE_AND_DIRTY(xptr, x);
  x = 0;

  alloc.destroy(y);
  alloc_io.destroy(yi);
  alloc.deallocate(y, 1);
  alloc_io.deallocate(yi, 1);

  if (argc != 2 || (n = atoi(argv[1])) <= 0) {
    GC_printf("Usage: cpptest <number_of_iterations>\n"
              "Assuming %d iterations\n",
              N_TESTS);
    n = N_TESTS;
  }
#  ifdef LINT2
  if (n > 30 * 1000)
    n = 30 * 1000;
#  endif

  for (iters = 1; iters <= n; iters++) {
    GC_printf("Starting iteration %d\n", iters);

    // Allocate some uncollectible objects and disguise their pointers.
    // Later we will check to see if the objects are still there.
    // We are checking to make sure these objects are uncollectible really.
    GC_uintptr_t as[1000];
    GC_uintptr_t bs[1000];
    for (i = 0; i < 1000; i++) {
      as[i] = Disguise(new (GC_NS_QUALIFY(NoGC)) A(i));
      bs[i] = Disguise(new (GC_NS_QUALIFY(NoGC)) B(i));
    }

    // Allocate a fair number of finalizable objects.
    // Later we will check to make sure they have gone away.
    for (i = 0; i < 1000; i++) {
      C *c = new C(2);
      // Stack allocation should work too.
      C c1(2);
      F *f;
      const D *d;
      d = ::new (USE_GC, D::CleanUp,
                 reinterpret_cast<void *>(static_cast<GC_uintptr_t>(i))) D(i);
      GC_reachable_here(d);
      f = new F;
      F **fa = new F *[1];
      fa[0] = f;
      (void)fa;
      delete[] fa;
      if (0 == i % 10)
        GC_CHECKED_DELETE(c);
    }

    // Allocate a very large number of collectible objects and drop
    // the references to them immediately, forcing many collections.
    for (i = 0; i < LARGE_CPP_ITER_CNT; i++) {
      const A *a;
      a = new (USE_GC) A(i);
      GC_reachable_here(a);
      B *b;
      b = new B(i);
      (void)b;
      b = new (USE_GC) B(i);
      if (0 == i % 10) {
        B::Deleting(1);
        GC_CHECKED_DELETE(b);
        B::Deleting(0);
      }
#  if defined(FINALIZE_ON_DEMAND) && !defined(GC_NO_FINALIZATION)
      GC_invoke_finalizers();
#  endif
    }

    // Make sure the uncollectible objects are still there.
    for (i = 0; i < 1000; i++) {
      A *a = static_cast<A *>(Undisguise(as[i]));
      B *b = static_cast<B *>(Undisguise(bs[i]));
      a->Test(i);
#  if defined(ADDRESS_SANITIZER) || defined(MEMORY_SANITIZER)
      // Workaround for ASan/MSan: the linker uses operator `delete`
      // implementation from `libclang_rt` instead of `gccpp` library (thus
      // causing incompatible `alloc`/`free`).
      GC_FREE(a);
#  else
      GC_CHECKED_DELETE(a);
#  endif
      b->Test(i);
      B::Deleting(1);
      GC_CHECKED_DELETE(b);
      B::Deleting(0);
#  if defined(FINALIZE_ON_DEMAND) && !defined(GC_NO_FINALIZATION)
      GC_invoke_finalizers();
#  endif
    }

    // Make sure most of the finalizable objects have gone away.
    C::Test();
    D::Test();
    F::Test();
  }

  x = *xptr;
  TEST_ASSERT(29 == x[0]);
  GC_printf("SUCCEEDED\n");
#endif
  return 0;
}
