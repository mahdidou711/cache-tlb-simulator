#include <stdio.h>
#include <assert.h>
#include "tlb.h"

int main(void) {
  /* 1. Iterate through six configurations. */
  int count = 0;
  LOOP_TLB_CONFIG {
    inittlb();
    assert(tsets == tsize / tway);
    assert(am == 0 && dtlb == 0);
    count++;
  }
  assert(count == 6);

  /* 2. Initialization, same-page hits, and LRU (tsize=8, tway=2, tsets=4). */
  tsize = 8;
  tway = 2;
  inittlb();

  ac(0);   assert(dtlb == 1); /* Page 0: miss. */
  ac(512); assert(dtlb == 1); /* Page 0: hit within the same 1024-byte page. */

  ac(4 * pagesize); assert(dtlb == 2); /* Page 4 (set 0): miss. */
  ac(0);            assert(dtlb == 2); /* Page 0: hit, making page 4 the least recently used. */
  ac(8 * pagesize); assert(dtlb == 3); /* Page 8 (set 0): miss, evicting page 4. */

  ac(0);            assert(dtlb == 3); /* Page 0 remains in the TLB: hit. */
  ac(4 * pagesize); assert(dtlb == 4); /* Page 4 was evicted: miss. */

  printf("All TLB tests passed (6 configurations, initialization, same-page hits, LRU)!\n");
  return 0;
}
