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
