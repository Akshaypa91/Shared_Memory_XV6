#include "types.h"
#include "user.h"
#include "shm.h"

int main(void) {
  int fail = 0;

  //a small allocation must still work
  /* yaha sbrk(4096) heap ko 4096 bytes yaani ek page se grow karne ki request karta hai
  Agar allocation successful hai to sbrk() purane heap end ka address return karta hai
  Agar allocation fail hota hai to -1 return hota hai */
  if(sbrk(4096) == (char*)-1){
    printf(1, "FAIL: small sbrk rejected\n");
    fail = 1;
  }

  //asking for the whole limit on top of what we have must fail
  char *cur = sbrk(0); //sbrk(0) heap ko grow nahi karta. Ye current heap end ka address return karta hai, jise cur mein save kiya gaya hai
  //yaha HEAP_LIMIT bytes curr heap end ke upar add karne ki request hai
  if(sbrk(HEAP_LIMIT) != (char*)-1){
    printf(1, "FAIL: sbrk past HEAP_LIMIT succeeded\n");
    fail = 1;
  }
  if(sbrk(0) != cur){
    printf(1, "FAIL: heap changed after a rejected sbrk\n");
    fail = 1;
  }

  //grow page by page until sbrk fails; heap must never pass the limit
  //loop bar bar ek page allocate karne ki koshish karta hai
  while(sbrk(4096) != (char*)-1);

  //final boundry check
  if((uint)sbrk(0) > HEAP_LIMIT) {
    printf(1, "FAIL: heap grew beyond HEAP_LIMIT\n");
    fail = 1;
  }

  if(fail == 0) {
    printf(1, "heap test passed\n");
  }
  else {
    printf(1, "heap test failed\n");
  }

  exit();
}