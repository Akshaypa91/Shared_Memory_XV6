#include "types.h"
#include "user.h"
#include "shm.h"            // for HEAP_LIMIT

int
main(void)
{
  int fail = 0;

  // 1. a small allocation must still work
  if(sbrk(4096) == (char*)-1){
    printf(1, "FAIL: small sbrk rejected\n");
    fail = 1;
  }

  // 2. asking for the whole limit on top of what we have must fail
  char *cur = sbrk(0);
  if(sbrk(HEAP_LIMIT) != (char*)-1){
    printf(1, "FAIL: sbrk past HEAP_LIMIT succeeded\n");
    fail = 1;
  }
  if(sbrk(0) != cur){
    printf(1, "FAIL: heap changed after a rejected sbrk\n");
    fail = 1;
  }

  // 3. grow page by page until sbrk fails; heap must never pass the limit
  while(sbrk(4096) != (char*)-1)
    ;
  if((uint)sbrk(0) > HEAP_LIMIT){
    printf(1, "FAIL: heap grew beyond HEAP_LIMIT\n");
    fail = 1;
  }

  printf(1, fail ? "heaptest FAILED\n" : "heaptest passed\n");
  exit();
}