/*
 * Check that a large object could be allocated, without expanding the heap
 * endlessly, if the black-listed pages are spread evenly over all the
 * addresses the heap might get (as, e.g., caused by the frame pointers
 * saved in thousands of the client-allocated coroutine stacks).
 */

#ifdef HAVE_CONFIG_H
#  include "config.h"
#endif

#include <stdio.h>
#include <stdlib.h>

#include "gc/gc_mark.h" /* should not precede include gc.h */

#define CHECK_OUT_OF_MEMORY(p)            \
  do {                                    \
    if (NULL == (p)) {                    \
      fprintf(stderr, "Out of memory\n"); \
      exit(69);                           \
    }                                     \
  } while (0)

#define MB ((GC_word)1 << 20)

/* The distance between the false pointers.     */
#define SPACING (4 * MB)

/* The addresses with the same offset in such an area share an element  */
/* of the black list (8 GB is for LARGE_CONFIG).                        */
#define PERIOD (8 * 1024 * MB)

#define N_FALSE_PTRS 2048 /* PERIOD / SPACING */
#define N_PHASES 32
#define N_OBJS 4

/* A bit bigger than what fits between the black-listed pages.  */
#define OBJ_SIZE (SPACING + 0x4000)

/* It should be a few times greater than N_PHASES * N_OBJS * OBJ_SIZE.  */
#define HEAP_LIMIT (2048 * MB)

/* It is a part of the root set.        */
GC_word false_ptrs[N_FALSE_PTRS];

/* A smaller distance, but only for the addresses near the heap.        */
#define DENSE_SPACING (64 * 1024)
#define N_DENSE_PTRS 4096
#define N_FILL_OBJS 4096

GC_word dense_ptrs[N_DENSE_PTRS];
GC_word fill_objs[N_FILL_OBJS];

/*
 * Check that an object could be allocated when the heap is close to its
 * limit, if there are many false pointers near the heap but not into it.
 */
static void
test_dense_area(void)
{
  int i;
  size_t heap_size = GC_get_heap_size();
  GC_word start, first = ~(GC_word)0, last = 0;

  /* Fill the heap. */
  for (i = 0; i < N_FILL_OBJS; i++) {
    GC_word a = (GC_word)GC_MALLOC_ATOMIC(8000);

    if (0 == a)
      CHECK_OUT_OF_MEMORY(NULL);
    if (GC_get_heap_size() > heap_size)
      break;
    fill_objs[i] = a;
    if (a < first)
      first = a;
    if (a > last)
      last = a;
  }

  start = (first & ~(GC_word)(DENSE_SPACING - 1))
          - (N_DENSE_PTRS / 2) * DENSE_SPACING;
  for (i = 0; i < N_DENSE_PTRS; i++) {
    GC_word a = start + (GC_word)i * DENSE_SPACING + DENSE_SPACING / 16;

    if (a + DENSE_SPACING < first || a > last + DENSE_SPACING)
      dense_ptrs[i] = a;
  }
  GC_gcollect();
  GC_set_max_heap_size(GC_get_heap_size() + 3 * MB);
  if (NULL == GC_MALLOC_ATOMIC(DENSE_SPACING + DENSE_SPACING / 2)) {
    fprintf(stderr, "Object is not allocated near the heap limit\n");
    exit(1);
  }

  for (i = 0; i < N_DENSE_PTRS; i++)
    dense_ptrs[i] = 0;
  for (i = 0; i < N_FILL_OBJS; i++)
    fill_objs[i] = 0;
}

int
main(void)
{
  int i, phase;

  GC_INIT();
  if (sizeof(GC_word) < 8) {
    printf("large_alloc_test skipped (the address space is small)\n");
    return 0;
  }

  /* Make the area of plausible heap addresses not less than PERIOD.  */
  GC_set_min_bytes_allocd((size_t)PERIOD);
  if (!GC_expand_hp((size_t)(7 * MB)))
    CHECK_OUT_OF_MEMORY(NULL);
  GC_set_min_bytes_allocd(1);
  test_dense_area();
  GC_set_max_heap_size(HEAP_LIMIT);

  for (phase = 0; phase < N_PHASES; phase++) {
    GC_word start = ((GC_word)GC_least_plausible_heap_addr & ~(SPACING - 1))
                    + SPACING + (GC_word)phase * (SPACING / N_PHASES);

    for (i = 0; i < N_FALSE_PTRS; i++) {
      false_ptrs[i] = start + (GC_word)i * SPACING;
    }
    GC_gcollect();
    for (i = 0; i < N_OBJS; i++) {
      /* Most of the objects are retained by the false pointers.      */
      if (NULL == GC_MALLOC_ATOMIC((size_t)OBJ_SIZE)) {
        fprintf(stderr,
                "Large object is not allocated, phase= %d,"
                " heap size= %lu MiB\n",
                phase, (unsigned long)(GC_get_heap_size() / MB));
        exit(1);
      }
    }
  }
  printf("Final heap size is %lu MiB\n",
         (unsigned long)(GC_get_heap_size() / MB));
  printf("SUCCEEDED\n");
  return 0;
}
