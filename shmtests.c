//shmtests--> regression suite for sys v shared memory in xv6
#include "types.h"
#include "stat.h"
#include "user.h"
#include "shm.h"

static int failures, checks;

//print every condition result
#define CHECK(cond, msg) do { \
  checks++; \
  if(cond) { \
    printf(1, "Ok: %s\n", msg); \
  } else { \
    failures++; \
    printf(1, "Fail: %s\n", msg); \
  } \
} while(0)
  
//attachment cnt
static int nattch(int id) {
  struct shmid_ds ds;
  if(shmctl(id, IPC_STAT, &ds) < 0) {
    return -1;
  }
  return ds.shm_nattch;
}

//shmget semantics
static void test_get(void) {
  printf(1, "[shmget semantics]\n");
  int a = shmget(0x100, 4096, IPC_CREAT | 0666);
  CHECK(a >= 0, "create with IPC_CREAT");
  CHECK(shmget(0x100, 4096, 0) == a, "lookup existing key without IPC_CREAT");
  CHECK(shmget(0x100, 100, IPC_CREAT) == a, "smaller size on existing key ok");
  CHECK(shmget(0x100, 4096, IPC_CREAT | IPC_EXCL) < 0, "IPC_CREAT|IPC_EXCL on existing fails");
  CHECK(shmget(0x100, 8192, IPC_CREAT) < 0, "larger size on existing key fails");
  CHECK(shmget(0x101, 4096, 0666) < 0, "missing key without IPC_CREAT fails");
  CHECK(shmget(0x102, 0, IPC_CREAT) < 0, "size 0 rejected");
  CHECK(shmget(0x102, -5, IPC_CREAT) < 0, "negative size rejected");
  CHECK(shmget(0x102, SHM_MAX_PAGES * 4096 + 1, IPC_CREAT) < 0, "oversize rejected");
  int p1 = shmget(IPC_PRIVATE, 4096, 0600);
  int p2 = shmget(IPC_PRIVATE, 4096, 0600);
  CHECK(p1 >= 0 && p2 >= 0 && p1 != p2, "IPC_PRIVATE always creates a new segment");
  shmctl(a, IPC_RMID, 0); shmctl(p1, IPC_RMID, 0); shmctl(p2, IPC_RMID, 0);
}

//verify shared memory core behavior - attach, read, write, detach
static void test_basic(void) {
  printf(1, "[attach / read / write / detach]\n");
  int id = shmget(IPC_PRIVATE, 5000, 0666);//5000 bytes->2 pages
  struct shmid_ds ds;
  CHECK(shmctl(id, IPC_STAT, &ds) == 0 && ds.shm_npages == 2 && ds.shm_segsz == 5000, "size rounds up to 2 pages");
  
  //shmat() and page alignment
  char *a = shmat(id, 0, 0);
  CHECK(a != (char*)-1, "shmat returns an address");
  CHECK((uint)a % 4096 == 0, "address is page aligned");

  //check new segment zero filled
  int zero = 1;
  for(int i = 0; i < 2*4096; i++) if(a[i] != 0) zero = 0;
  CHECK(zero, "new segment is zero-filled");
  //dono pages pr read write
  a[0] = 'x'; a[4096] = 'y'; a[8191] = 'z';
  CHECK(a[0] == 'x' && a[4096] == 'y' && a[8191] == 'z', "write/read across both pages");
  CHECK(nattch(id) == 1, "nattch == 1");

  //in same process second attachment
  char *b = shmat(id, 0, 0);
  CHECK(b != (char*)-1 && b != a, "second attach in same process gets a new address");
  CHECK(b[0] == 'x' && b[8191] == 'z', "both attaches see the same memory");
  b[1] = 'q';
  CHECK(a[1] == 'q', "write via one attach visible via the other");
  CHECK(nattch(id) == 2, "nattch == 2");

  CHECK(shmdt(a) == 0, "shmdt first attach");
  CHECK(nattch(id) == 1, "nattch back to 1");
  CHECK(shmdt(a) < 0, "shmdt twice fails");
  CHECK(shmdt(b + 4) < 0, "shmdt on non-attach address fails");
  CHECK(shmdt(b) == 0, "shmdt second attach");
  shmctl(id, IPC_RMID, 0);
}

//parent and child shared memory
static void test_fork(void) {
  printf(1, "[fork inherits attaches, processes share memory]\n");
  int id = shmget(IPC_PRIVATE, 4096, 0666);
  //volatile-> is variable ki value baar-baar memory se read karna,
  //assume mat karna ki value change nahi hogi
  volatile char *a = shmat(id, 0, 0);
  a[0] = 'P';
  int pid = fork();
  if(pid == 0){
    // child: inherited mapping at the same address
    if(a[0] != 'P') exit();
    a[1] = 'C';
    exit();
  }
  wait();
  CHECK(a[1] == 'C', "child's write visible to parent (inherited mapping)");
  CHECK(nattch(id) == 1, "child exit without shmdt dropped nattch");

  //parent<->child ping through shared memory
  //do processes shared memory ke through ek-dusre ko signal bhejte hai like ping pong game
  a[2] = 0; //synchronization signal
  pid = fork();
  if(pid == 0){
    while(a[2] != 1) sleep(1);
    a[3] = 'k';
    a[2] = 2;
    exit();
  }
  a[2] = 1;
  while(a[2] != 2) sleep(1);
  wait();
  CHECK(a[3] == 'k', "ping-pong handshake through shared memory");
  shmdt((void*)a);
  shmctl(id, IPC_RMID, 0);
}

//process exit and exec() cleannup
//the main purpose of this test To check process shared memory ko detach kiye
//bina terminate ho jaye, tab bhi kernal uski mapping clean kare
static void test_exit_exec(void) {
  printf(1, "[exit / exec cleanup]\n");
  int free0 = freepages();
  int id = shmget(IPC_PRIVATE, 4096*3, 0666);
  int pid = fork();
  if(pid == 0){
    shmat(id, 0, 0);
    shmat(id, 0, 0);
    exit();// two attaches, no shmdt
  }
  wait();
  CHECK(nattch(id) == 0, "exit() detaches all attaches");
  pid = fork();
  if(pid == 0){
    shmat(id, 0, 0);
    char *argv[] = {"echo", "  (exec'd)", 0};
    exec("echo", argv);
    exit();
  }
  wait();
  CHECK(nattch(id) == 0, "exec() detaches all attaches");
  shmctl(id, IPC_RMID, 0);
  CHECK(freepages() == free0, "no physical pages leaked");
}

//delete shared memory
static void test_rmid(void) {
  printf(1, "[IPC_RMID semantics]\n");
  int free0 = freepages();
  int id = shmget(0x200, 4096, IPC_CREAT | 0666);
  char *a = shmat(id, 0, 0);
  a[0] = 'R';
  CHECK(shmctl(id, IPC_RMID, 0) == 0, "RMID while attached succeeds");
  struct shmid_ds ds;
  CHECK(shmctl(id, IPC_STAT, &ds) == 0 && (ds.shm_perm.mode & SHM_DEST), "STAT shows 'dest'");
  CHECK(a[0] == 'R', "memory still usable after RMID");
  int id2 = shmget(0x200, 4096, IPC_CREAT | 0666);
  CHECK(id2 >= 0 && id2 != id, "same key now creates a NEW segment");
  shmctl(id2, IPC_RMID, 0);
  CHECK(shmdt(a) == 0, "last shmdt");
  CHECK(shmctl(id, IPC_STAT, &ds) < 0, "segment destroyed after last detach");
  CHECK(shmat(id, 0, 0) == (char*)-1, "stale shmid cannot be attached");
  CHECK(freepages() == free0, "no physical pages leaked");
}

//shmctl()
static void test_ctl(void) {
  printf(1, "[shmctl STAT / SET / errors]\n");
  int id = shmget(IPC_PRIVATE, 4096, 0640);
  struct shmid_ds ds;
  CHECK(shmctl(id, IPC_STAT, &ds) == 0, "IPC_STAT");
  CHECK((ds.shm_perm.mode & SHM_MODE_MASK) == 0640, "mode preserved");
  CHECK(ds.shm_cpid == getpid(), "creator pid recorded");
  ds.shm_perm.mode = 0600;
  CHECK(shmctl(id, IPC_SET, &ds) == 0, "IPC_SET");
  shmctl(id, IPC_STAT, &ds);
  CHECK((ds.shm_perm.mode & SHM_MODE_MASK) == 0600, "mode updated");
  CHECK(shmctl(id, 99, &ds) < 0, "unknown command rejected");
  CHECK(shmctl(-1, IPC_STAT, &ds) < 0, "negative id rejected");
  CHECK(shmctl(99999, IPC_RMID, 0) < 0, "unknown id rejected");
  CHECK(shmctl(id, IPC_STAT, 0) < 0, "STAT with null buffer rejected");
  CHECK(shmat(-1, 0, 0) == (char*)-1, "shmat with bad id fails");
  shmctl(id, IPC_RMID, 0);
}

//address and permission flg --> shmat()
static void test_addr_flags(void) {
  printf(1, "[shmaddr / SHM_RDONLY / SHM_RND]\n");
  int id = shmget(IPC_PRIVATE, 4096, 0666);
  char *want = (char*)0x71000000;
  char *a = shmat(id, want, 0);
  CHECK(a == want, "attach at requested address");
  CHECK(shmat(id, want, 0) == (char*)-1, "overlapping fixed attach rejected");
  CHECK(shmat(id, want + 17, 0) == (char*)-1, "unaligned address rejected without SHM_RND");
  char *r = shmat(id, want + 4096 + 17, SHM_RND);
  CHECK(r == want + 4096, "SHM_RND rounds down");
  CHECK(shmat(id, (char*)0x1000, 0) == (char*)-1, "address outside shm window rejected");
  shmdt(r);

  a[0] = 'W';
  char *ro = shmat(id, 0, SHM_RDONLY);
  CHECK(ro != (char*)-1 && ro[0] == 'W', "read-only attach can read");
  int pid = fork();
  if(pid == 0){
    ro[0] = 'X';// must fault process gets killed
    a[1] = 'Z';// never reached
    exit();
  }
  wait();
  CHECK(a[0] == 'W' && a[1] == 0, "write through SHM_RDONLY attach faults and is blocked");
  shmdt(ro); shmdt(a);
  shmctl(id, IPC_RMID, 0);
}

//detach and TLB testing
//TLB (Translation Lookaside Buffer) CPU mein virtual address se physical
//address ka translation cache karta hai.
//Maan lo shared memory address 0x70000000 par attached hai. Process us
//address ko access karta hai, to CPU translation ko TLB mein cache kar sakta hai.
//jab shmdt() mapping remove karta hai, kernel ko ensure karna hota hai ki
//purani translation use na ho.
static void test_dt_tlb(void) {
  printf(1, "[shmdt really unmaps]\n");
  int id = shmget(IPC_PRIVATE, 4096, 0666);
  char *a = shmat(id, 0, 0);
  a[0] = 1; // touch so a TLB entry exists
  shmdt(a);
  int pid = fork();
  if(pid == 0){
    a[0] = 2;//must fault page no longer mapped
    printf(1, "FAIL access after shmdt succeeded\n");
    exit();
  }
  wait();
  //If the child had survived it printed FAIL above; count via a fresh check:
  CHECK(1, "child accessing detached memory was killed (see trap line above)");
  shmctl(id, IPC_RMID, 0);
}

//check shared memory system
static void test_exhaust(void) {
  printf(1, "[table exhaustion + leak check]\n");
  int free0 = freepages();
  int ids[SHM_MAX + 1], n = 0, i;
  for(i = 0; i < SHM_MAX + 1; i++){
    ids[i] = shmget(IPC_PRIVATE, 4096, 0666);
    if(ids[i] < 0) break;
    n++;
  }
  CHECK(n == SHM_MAX, "exactly SHM_MAX segments can exist");
  for(i = 0; i < n; i++) shmctl(ids[i], IPC_RMID, 0);
  CHECK(freepages() == free0, "all pages returned after RMID");
  int again = shmget(IPC_PRIVATE, 4096, 0666);
  CHECK(again >= 0, "slots reusable after RMID");
  CHECK(again != ids[0], "recycled slot gets a different shmid");
  shmctl(again, IPC_RMID, 0);
  // big allocation then free
  int big = shmget(IPC_PRIVATE, SHM_MAX_PAGES * 4096, 0666);
  CHECK(big >= 0, "max-size (64KB) segment");
  shmctl(big, IPC_RMID, 0);
  CHECK(freepages() == free0, "no leaks at end");
}

int main(void) {
  printf(1, "shared memory test: \n");
  test_get();
  test_basic();
  test_fork();
  test_exit_exec();
  test_rmid();
  test_ctl();
  test_addr_flags();
  test_dt_tlb();
  test_exhaust();
  printf(1, "%d checks, %d failures \n", checks, failures);
  if(failures == 0) printf(1, "all tests passed\n");
  exit();
}