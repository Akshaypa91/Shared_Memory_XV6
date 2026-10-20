#include "types.h"
#include "stat.h"
#include "user.h"
#include "shm.h"

//creating the defs ok means the call should succeed and fail means that the call should fail
#define EXPECT_OK 1
#define EXPECT_FAIL -1

static char testname[16];
static int passed, failed;

//creating the pass fail calls basically just print statements also updating the the cnt
static void pass(){
  printf(1, "%s pass\n", testname); passed++; 
}
static void fail(){ 
  printf(1, "%s fail\n", testname); failed++; 
}

// succeeded is 1 if the call under test succeeded, 0 if it failed.
static void verdict(int succeeded, int expected) {
  if((succeeded && (expected == EXPECT_OK)) || (!succeeded && (expected == EXPECT_FAIL))) {
    pass();
  }
  else {
    fail();
  }
}

#define PAGE 4096
#define NOADDR 0 //zero address

// helpers functions
static int mk(int pages){ 
  return shmget(IPC_PRIVATE, pages * PAGE, 0666);
}

static char* at(int id){
  return shmat(id, 0, 0);
}

static void drop(int id, char *a) {
  if(a != (char*)-1) {
    shmdt(a);
    shmctl(id, IPC_RMID, 0);
  }
}

//find mapping updated address after defragmentation
// address of segment id after a compaction-> its new one if it was moved
static char* newaddr(struct shm_frag *f, int id, char *old) {
  uint i;
  for(i = 0; i < f->moved && i < SHM_FRAG_MAX; i++) {
    if(f->moves[i].shmid == id) {
      return (char*)f->moves[i].to; //return mapping new va
    }
  }
  return old; //old address
}

//free gaps cnt
static uint gaps(void) {
  struct shm_frag f;
  shmdefrag(0, &f);
  return f.gaps_before;
}

enum {
  DF_REPORT_ONLY,
  DF_MERGE_TAIL,
  DF_MERGE_MIDDLE,
  DF_BEST_FIT_SMALL,
  DF_BEST_FIT_BIG,
  DF_COMPACT_MOVES,
  DF_COMPACT_ADDR,
  DF_COMPACT_ONE_GAP,
  DF_COMPACT_DATA,
  DF_ALREADY_COMPACT,
  DF_EMPTY,
  DF_FIXED_STAYS,
  DF_FIXED_REPORT,
  DF_MANY_HOLES,
  DF_NATTCH_SAME,
  DF_CHILD_PRIVATE, DF_NO_LEAK, DF_NULL_BUF,
  DF_LARGEST_GROWS
};

struct df_case {
  char testname[16];
  int  scenario;
  int  expected;
} df_cases[] = {
  {"defrag.1", DF_REPORT_ONLY, EXPECT_OK}, //report only: nothing moves
  {"defrag.2", DF_MERGE_TAIL, EXPECT_OK}, //detach last blocks: hole merges into the tail gap
  {"defrag.3", DF_MERGE_MIDDLE, EXPECT_OK}, //detach two neighbours: they are ONE gap
  {"defrag.4", DF_BEST_FIT_SMALL, EXPECT_OK }, //1 page goes into the 1-page hole, not the 3-page one
  {"defrag.5", DF_BEST_FIT_BIG, EXPECT_OK}, //3 pages go into the 3-page hole
  {"defrag.6", DF_COMPACT_MOVES, EXPECT_OK}, //compaction moves exactly the blocks above the hole
  {"defrag.7", DF_COMPACT_ADDR, EXPECT_OK }, //moved block lands exactly where the hole was
  {"defrag.8", DF_COMPACT_ONE_GAP, EXPECT_OK}, // after compaction there is a single gap
  {"defrag.9", DF_COMPACT_DATA, EXPECT_OK }, // contents survive the move
  {"defrag.10", DF_ALREADY_COMPACT, EXPECT_OK}, //nothing to do -> 0 moved
  {"defrag.11", DF_EMPTY, EXPECT_OK }, //no attaches: one gap, whole window
  {"defrag.12", DF_FIXED_STAYS, EXPECT_OK}, // address chosen by caller is never moved
  {"defrag.13", DF_FIXED_REPORT, EXPECT_OK}, // ... and other blocks still compact around it
  {"defrag.14", DF_MANY_HOLES, EXPECT_OK }, //8 attaches / 8 holes -> 7 moved, 1 gap
  {"defrag.15", DF_NATTCH_SAME, EXPECT_OK}, // shmid_ds.shm_nattch unchanged by a move
  {"defrag.16", DF_CHILD_PRIVATE, EXPECT_OK}, //child compacts, parent's addresses unchanged, memory still shared
  {"defrag.17", DF_NO_LEAK, EXPECT_OK}, //many cycles, no physical page lost
  {"defrag.18", DF_NULL_BUF, EXPECT_FAIL }, //shmdefrag(1, 0) is rejected
  {"defrag.19", DF_LARGEST_GROWS, EXPECT_OK}, //largest free gap does not shrink
};

static void run_df(struct df_case *t) {
  struct shm_frag f;
  int a, b, c, d, e, i, ok = 0;
  char *pa, *pb, *pc, *pd, *pe;

  strcpy(testname, t->testname);
  switch(t->scenario){

  //sirf fragmentation report karna bina kisi mapping ko move kiye
  case DF_REPORT_ONLY:// A B C, hole at B
    a = mk(1);
    b = mk(1);
    c = mk(1);

    pa = at(a);
    pb = at(b);
    pc = at(c);

    shmdt(pb);
    shmdefrag(0, &f);
    ok = (f.moved == 0 && f.gaps_before == 2 && f.gaps_after == 2 && shmdt(pc) == 0);
    drop(a, pa);
    drop(b, (char*)-1);
    drop(c, (char*)-1);
    break;

  //Adjacent free spaces ek hi gap mein count hon
  case DF_MERGE_TAIL:// A B C ; detach C then B -> hole joins the tail
    a = mk(1);
    b = mk(1);
    c = mk(1);

    pa = at(a);
    pb = at(b);
    pc = at(c);

    shmdt(pc); shmdt(pb);
    ok = (gaps() == 1);
    drop(a, pa);
    drop(b, (char*)-1);
    drop(c, (char*)-1);
    break;

  //beech mein do adjacent detached segments ko ek gap maana jaaye
  case DF_MERGE_MIDDLE:// A B C D ; detach B and C -> one hole, plus the tail
    a = mk(1);
    b = mk(1);
    c = mk(1);
    d = mk(1);

    pa = at(a);
    pb = at(b);
    pc = at(c);
    pd = at(d);

    shmdt(pb); shmdt(pc);
    ok = (gaps() == 2); //[B+C] and the tail, NOT three gaps
    drop(a, pa);
    drop(b, (char*)-1);
    drop(c, (char*)-1);
    drop(d, pd);
    break;

  //Ek page segment ko sabse chhote suitable gap mein allocate karna
  case DF_BEST_FIT_SMALL:
  //three page segment ko 3-page wale gap mein allocate karna
  case DF_BEST_FIT_BIG: {
    // P1 | H1 (3 pages) | P2 | H2 (1 page) | P3     then free H1 and H2
    int p1 = mk(1), h1 = mk(3), p2 = mk(1), h2 = mk(1), p3 = mk(1);
    int n;
    char *q1 = at(p1), *x1 = at(h1), *q2 = at(p2), *x2 = at(h2), *q3 = at(p3);
    char *pn;

    shmdt(x1); shmdt(x2); //holes: 3 pages at +1, 1 page at +5, then the tail
    n = mk(t->scenario == DF_BEST_FIT_SMALL ? 1 : 3);
    pn = at(n);

    if(t->scenario == DF_BEST_FIT_SMALL != 0) {
      ok = ((uint)pn == (uint)q1 + 5 * PAGE); //the 1-page hole (first-fit would use the 3-page one)
    }
    else {
      ok = ((uint)pn == (uint)q1 + 1 * PAGE); //the 3-page hole
    }
    drop(n, pn);
    drop(p1, q1);
    drop(h1, (char*)-1);
    drop(p2, q2);
    drop(h2, (char*)-1);
    drop(p3, q3);
    break;
  }

  //compaction mein kitni mappings move hoti hai
  case DF_COMPACT_MOVES: //A B C D, hole at B -> C and D move
    a = mk(1);
    b = mk(1);
    c = mk(1);
    d = mk(1);

    pa = at(a);
    pb = at(b);
    pc = at(c);
    pd = at(d);

    shmdt(pb);
    ok = (shmdefrag(1, &f) == 2 && f.moved == 2);
    drop(a, pa);
    drop(b, (char*)-1);
    drop(c, newaddr(&f, c, pc));
    drop(d, newaddr(&f, d, pd));
    break;

  //mapping ko exact expected address par move kiya jaaye
  case DF_COMPACT_ADDR: //A B C, hole at B -> C lands on B's old address
    a = mk(1);
    b = mk(1);
    c = mk(1);

    pa = at(a);
    pb = at(b);
    pc = at(c);

    shmdt(pb);
    shmdefrag(1, &f);
    ok = (f.moved == 1 && f.moves[0].shmid == c && f.moves[0].from == (uint)pc && f.moves[0].to == (uint)pb);
    drop(a, pa);
    drop(b, (char*)-1);
    drop(c, newaddr(&f, c, pc));
    break;

  //compaction ke baad saare free gaps merge hokar ek continuous gap ban jaayein
  case DF_COMPACT_ONE_GAP:
    a = mk(1);
    b = mk(1);
    c = mk(1);
    d = mk(1);

    pa = at(a);
    pb = at(b);
    pc = at(c);
    pd = at(d);

    shmdt(pa);
    shmdt(pc); //two holes
    shmdefrag(1, &f);
    ok = (f.gaps_before == 3 && f.gaps_after == 1 && f.largest_after == f.free_bytes);
    drop(a, (char*)-1);
    drop(b, newaddr(&f, b, pb));
    drop(c, (char*)-1);
    drop(d, newaddr(&f, d, pd));
    break;

  //move ke baad shared memory data safe rahe
  case DF_COMPACT_DATA:
    a = mk(1);
    b = mk(1);
    c = mk(1);

    pa = at(a);
    pb = at(b);
    pc = at(c);
    strcpy(pc, "survives the move");
    shmdt(pb);
    shmdefrag(1, &f);
    ok = (f.moved == 1 && strcmp((char*)f.moves[0].to, "survives the move") == 0);
    drop(a, pa);
    drop(b, (char*)-1);
    drop(c, newaddr(&f, c, pc));
    break;

  //Jab already compact ho toh unnecessary movement na ho
  case DF_ALREADY_COMPACT:
    a = mk(1);
    b = mk(1);

    pa = at(a);
    pb = at(b);
    ok = (shmdefrag(1, &f) == 0 && f.gaps_after == 1);
    drop(a, pa);
    drop(b, pb);
    break;

  //jab koi shared memory segment attached nahi hai
  case DF_EMPTY:
    shmdefrag(1, &f);
    ok = (f.moved == 0 && f.gaps_before == 1 && f.free_bytes == SHM_TOP - SHM_BASE &&
          f.largest_before == SHM_TOP - SHM_BASE);
    break;

  //Caller ke manually selected address ko move na kiya jaye
  case DF_FIXED_STAYS: //B sits at an address the caller chose
    a = mk(1);
    b = mk(1);

    pa = at(a);

    pb = shmat(b, (void*)0x71000000, 0);
    strcpy(pb, "fixed");
    shmdt(pa);
    ok = (shmdefrag(1, &f) == 0 && pb == (char*)0x71000000 && strcmp(pb, "fixed") == 0);
    drop(a, (char*)-1);
    drop(b, pb);
    break;

  //Ffixed mapping ko chhodkar dusri mappings compact ho sakti hain
  case DF_FIXED_REPORT: //A(kernel) B(fixed far away) C(kernel); free A
    a = mk(1);
    b = mk(1);
    c = mk(1);

    pa = at(a);

    pb = shmat(b, (void*)0x71000000, 0);
    pc = at(c);
    shmdt(pa);
    shmdefrag(1, &f);
    ok = (f.moved == 1 && f.moves[0].to == (uint)pa && pb == (char*)0x71000000);
    drop(a, (char*)-1);
    drop(b, pb);
    drop(c, newaddr(&f, c, pc));
    break;

  //Bahut sare segments aur holes ke saath compaction
  case DF_MANY_HOLES: { //16 one-page segments, free every odd one
    int id[16]; char *p[16];
    for(i = 0; i < 16; i++){
      id[i] = mk(1); p[i] = at(id[i]);
    }
    
    for(i = 1; i < 16; i += 2) {
       shmdt(p[i]);
    }
    shmdefrag(1, &f);
    ok = (f.moved == 7 && f.gaps_before == 8 && f.gaps_after == 1);
    for(i = 0; i < 16; i++) {
      drop(id[i], (i % 2) ? (char*)-1 : newaddr(&f, id[i], p[i]));
    }
    break;
  }

  //virtual mapping move karne se segment ka attachment cnt change na ho
  case DF_NATTCH_SAME: {
    struct shmid_ds ds;
    a = mk(1);
    b = mk(1);
    c = mk(1);

    pa = at(a);
    pb = at(b);
    pc = at(c);
    shmdt(pb);
    shmdefrag(1, &f);
    ok = (shmctl(c, IPC_STAT, &ds) == 0 && ds.shm_nattch == 1);
    drop(a, pa);
    drop(b, (char*)-1);
    drop(c, newaddr(&f, c, pc));
    break;
  }

  //child process ki compaction parent ke virtual addresses ko change na
  //kare lekin shared physical memory ka data common rahe
  case DF_CHILD_PRIVATE:
    a = mk(1);
    b = mk(1);
    c = mk(1);

    pa = at(a);
    pb = at(b);
    pc = at(c);

    strcpy(pc, "parent");
    shmdt(pb);
    if(fork() == 0){
      shmdefrag(1, &f);
      if(f.moved == 1) strcpy((char*)f.moves[0].to, "child");//write through the NEW address
      exit();
    }
    wait();
    ok = (strcmp(pc, "child") == 0 && gaps() == 2); //parent: same address, still a hole
    drop(a, pa);
    drop(b, (char*)-1);
    drop(c, pc);
    break;

  //repeated compaction ke dauraan physical pages leak na ho
  case DF_NO_LEAK: {
    int before, after;
    a = mk(1); pa = at(a); shmdt(pa); shmctl(a, IPC_RMID, 0); //warm up the page-table page
    before = freepages();
    for(i = 0; i < 100; i++){
      a = mk(1);
      b = mk(2);
      c = mk(1);

      pa = at(a);
      pb = at(b);
      pc = at(c);
      shmdt(pb);
      shmdefrag(1, &f);
      shmdt(pa); shmdt(newaddr(&f, c, pc));
      shmctl(a, IPC_RMID, 0); shmctl(b, IPC_RMID, 0); shmctl(c, IPC_RMID, 0);
    }
    after = freepages();
    ok = (before == after);
    break;
  }

  //null output pointer ko reject kiya jaye
  case DF_NULL_BUF:
    ok = (shmdefrag(1, 0) >= 0);
    break;

  //compaction ke baad sabse bada free gap chhota na ho
  case DF_LARGEST_GROWS:
    a = mk(1);
    b = mk(1);
    c = mk(1);

    pa = at(a);
    pb = at(b);
    pc = at(c);
    shmdt(pa);
    shmdefrag(1, &f);
    ok = (f.largest_after >= f.largest_before);
    drop(a, (char*)-1);
    drop(b, newaddr(&f, b, pb));
    drop(c, newaddr(&f, c, pc));
    break;
  }
  (void)pe;
  (void)e;
  verdict(ok, t->expected);
}

#define NELEMS(x) ((int)(sizeof(x) / sizeof((x)[0])))

int main() {
  int i;
  printf(1, "shm allocator / defragmentation\n");
  for(i = 0; i < NELEMS(df_cases); i++) {
    run_df(&df_cases[i]);
  }
  printf(1, "%d tests, %d passed, %d failed\n", passed + failed, passed, failed);
  if(failed == 0){
    printf(1, "ALL PASS\n");
  }
  exit();
}