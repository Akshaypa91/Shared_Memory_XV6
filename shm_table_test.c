
//proposed format for code testing

// #include <stdio.h>
// #include <string.h>
// #include <stdlib.h>
// #include <unistd.h>
// #include <fcntl.h>
// /* checking if open() syscall works 
// •⁠  ⁠open takes three arguments: pathname, flags, mode
// •⁠  ⁠vary pathname: correct path, non-existent path
//         pathname of a file with r permission, without r permissions
//         pathname of a file with w permission, without w permissions
// */
// struct testcase {
//     char testname[16];
//     char filename[16];
//     int flags;
//     int expected_result;
// } testcases[] =  {
//     { "open.1",
//       "/etc/passwd",
//       O_RDONLY,
//       3
//     },
//     { "open.2",
//       "/etc/passwd",
//       O_WRONLY,
//      -1
//     },
//     { "open.3",
//       "/etc/dfdf",
//       O_WRONLY,
//      -1
//     }
// };
// char testname[16];
// int pass() {
//     printf("%s pass\n", testname);
// }
// int fail() {
//     printf("%s fail\n", testname);
// }
// int warn() {
//     printf("%s warn\n", testname);
// }
// void test(struct testcase t) {
//     int fd;
//     fd = open(t.filename, t.flags);
//     strcpy(testname, t.testname);
//     if(fd == t.expected_result) {
//         pass();
//     }
//     else  {
//         fail();
//     }
// }
// int main(int argc, char *argv[]) {
 
//     int i;
//     for(i = 0; i < sizeof(testcases)/sizeof(struct testcase) ; i++)
//         test(testcases[i]);
 
// }

//name ip expected result
//<tname> pass or fail

#include "types.h"
#include "stat.h"
#include "user.h"
#include "shm.h"

//creating the defs ok means the call should succeed and fail means that the call should fail
#define EXPECT_OK    1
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
  if((succeeded && (expected == EXPECT_OK)) || (!succeeded && (expected == EXPECT_FAIL)))
    pass();
  else
    fail();
}

#define PAGE 4096
#define NOADDR 0

//creating the struct for the shm_get testcases
struct get_case {
  char testname[16];
  int  pre_key, pre_size;
  int  key, size, flags;
  int  expected;
}get_cases[] = {
  // creating
  { "shmget.1",  0, 0,       0x1001, PAGE,              IPC_CREAT | 0666, EXPECT_OK },    // new key
  { "shmget.2",  0, 0,       0x1002, PAGE,              0666,             EXPECT_FAIL },  // missing key, no IPC_CREAT
  { "shmget.3",  0, 0,       IPC_PRIVATE, PAGE,         0666,             EXPECT_OK },    // private always creates
  { "shmget.4",  0, 0,       0x1003, PAGE,              IPC_CREAT | IPC_EXCL | 0666, EXPECT_OK },  // EXCL on a new key
  // sizes
  { "shmget.5",  0, 0,       0x1004, 0,                 IPC_CREAT | 0666, EXPECT_FAIL },  // size 0
  { "shmget.6",  0, 0,       0x1005, -1,                IPC_CREAT | 0666, EXPECT_FAIL },  // negative size
  { "shmget.7",  0, 0,       0x1006, 1,                 IPC_CREAT | 0666, EXPECT_OK },    // 1 byte rounds up to a page
  { "shmget.8",  0, 0,       0x1007, SHM_MAX_PAGES * PAGE,     IPC_CREAT | 0666, EXPECT_OK },    // largest allowed
  { "shmget.9",  0, 0,       0x1008, SHM_MAX_PAGES * PAGE + 1, IPC_CREAT | 0666, EXPECT_FAIL },  // one byte too big
  // key already exists
  { "shmget.10", 0x1009, PAGE,     0x1009, PAGE,        0,                EXPECT_OK },    // plain lookup
  { "shmget.11", 0x100a, PAGE,     0x100a, PAGE,        IPC_CREAT | IPC_EXCL | 0666, EXPECT_FAIL },  // EXCL on existing
  { "shmget.12", 0x100b, PAGE,     0x100b, 2 * PAGE,    IPC_CREAT | 0666, EXPECT_FAIL },  // asks for more than exists
  { "shmget.13", 0x100c, 2 * PAGE, 0x100c, PAGE,        IPC_CREAT | 0666, EXPECT_OK },    // asks for less which is fine
  { "shmget.14", 0x100d, PAGE,     0x100d, PAGE,        IPC_CREAT | 0666, EXPECT_OK },    // IPC_CREAT on existing = lookup
};

static void run_get(struct get_case *t) {
  int pre = -1, id;
  strcpy(testname, t->testname);
  if(t->pre_key)
    pre = shmget(t->pre_key, t->pre_size, IPC_CREAT | 0666);
  id = shmget(t->key, t->size, t->flags);
  verdict(id >= 0, t->expected);
  if(id >= 0) shmctl(id, IPC_RMID, 0);
  if(pre >= 0) shmctl(pre, IPC_RMID, 0);
}


//for shmat
enum { SEG_VALID, SEG_NEGATIVE, SEG_UNKNOWN, SEG_STALE };

struct at_case {
  char testname[16];
  int  target;
  int  segsize;
  uint addr;
  int  flags;
  int  pre_attach;
  int  expected;
} at_cases[] = {
  // which segment
  { "shmat.1",  SEG_VALID,    PAGE,     NOADDR,     0,          0, EXPECT_OK },
  { "shmat.2",  SEG_VALID,    PAGE,     NOADDR,     SHM_RDONLY, 0, EXPECT_OK },
  { "shmat.3",  SEG_NEGATIVE, PAGE,     NOADDR,     0,          0, EXPECT_FAIL },   // shmid -5
  { "shmat.4",  SEG_UNKNOWN,  PAGE,     NOADDR,     0,          0, EXPECT_FAIL },   // shmid never handed out
  { "shmat.5",  SEG_STALE,    PAGE,     NOADDR,     0,          0, EXPECT_FAIL },   // shmid of a removed segment
  // chosen addresses
  { "shmat.6",  SEG_VALID,    PAGE,     0x71000000, 0,          0, EXPECT_OK },     // aligned, inside the window
  { "shmat.7",  SEG_VALID,    PAGE,     0x71000010, 0,          0, EXPECT_FAIL },   // not page aligned
  { "shmat.8",  SEG_VALID,    PAGE,     0x71000010, SHM_RND,    0, EXPECT_OK },     // SHM_RND rounds it down
  { "shmat.9",  SEG_VALID,    PAGE,     0x00001000, 0,          0, EXPECT_FAIL },   // far below the window
  { "shmat.10", SEG_VALID,    PAGE,     SHM_BASE - PAGE, 0,     0, EXPECT_FAIL },   // one page below the window
  { "shmat.11", SEG_VALID,    PAGE,     SHM_TOP - PAGE,  0,     0, EXPECT_OK },     // last page of the window
  { "shmat.12", SEG_VALID,    PAGE,     SHM_TOP,    0,          0, EXPECT_FAIL },   // first page after the window
  { "shmat.13", SEG_VALID,    2 * PAGE, SHM_TOP - PAGE, 0,      0, EXPECT_FAIL },   // 2 pages stick out of the window
  { "shmat.14", SEG_VALID,    PAGE,     0x71000000, 0,          1, EXPECT_FAIL },   // address already attached
};

static void run_at(struct at_case *t) {
  int id = shmget(IPC_PRIVATE, t->segsize, 0666);
  int use = id;
  char *pre = (char*)-1, *a;

  strcpy(testname, t->testname);
  if(t->target == SEG_NEGATIVE)
    use = -5;
  else if(t->target == SEG_UNKNOWN)
    use = 999999;
  else if(t->target == SEG_STALE){
    int s = shmget(IPC_PRIVATE, PAGE, 0666);
    shmctl(s, IPC_RMID, 0);                  // nobody attached: destroyed at once
    use = s;
  }
  if(t->pre_attach)
    pre = shmat(id, (void*)t->addr, 0);
  a = shmat(use, (void*)t->addr, t->flags);
  verdict(a != (char*)-1, t->expected);
  if(a != (char*)-1) shmdt(a);
  if(pre != (char*)-1) shmdt(pre);
  shmctl(id, IPC_RMID, 0);
}

//shmdt
enum { DT_NORMAL, DT_TWICE, DT_NOT_ATTACHED, DT_MIDDLE, DT_NULL, DT_ONE_OF_TWO, DT_AFTER_RMID };
struct dt_case {
  char testname[16];
  int  scenario;
  int  expected;
} dt_cases[] = {
  { "shmdt.1", DT_NORMAL,       EXPECT_OK },     // detach what was attached
  { "shmdt.2", DT_TWICE,        EXPECT_FAIL },   // the second shmdt of the same address
  { "shmdt.3", DT_NOT_ATTACHED, EXPECT_FAIL },   // an address nothing is attached at
  { "shmdt.4", DT_MIDDLE,       EXPECT_FAIL },   // inside an attach, not its start
  { "shmdt.5", DT_NULL,         EXPECT_FAIL },   // address 0
  { "shmdt.6", DT_ONE_OF_TWO,   EXPECT_OK },     // two attaches of one segment: detach one
  { "shmdt.7", DT_AFTER_RMID,   EXPECT_OK },     // detach after IPC_RMID still works
};

static void run_dt(struct dt_case *t) {
  int id = shmget(IPC_PRIVATE, PAGE, 0666);
  char *a = shmat(id, 0, 0), *b = (char*)-1;
  int ok = 0;

  strcpy(testname, t->testname);
  switch(t->scenario){
  case DT_NORMAL:
    ok = (shmdt(a) == 0);
    a = (char*)-1;
    break;
  case DT_TWICE:
    shmdt(a);
    ok = (shmdt(a) == 0);                    // the call under test
    a = (char*)-1;
    break;
  case DT_NOT_ATTACHED:
    shmdt(a);
    a = (char*)-1;
    ok = (shmdt((void*)0x70000000) == 0);    // nothing is attached there now
    break;
  case DT_MIDDLE:
    ok = (shmdt(a + 4) == 0);                // `a` is still attached, cleaned up below
    break;
  case DT_NULL:
    ok = (shmdt(0) == 0);
    break;
  case DT_ONE_OF_TWO:
    b = shmat(id, 0, 0);
    ok = (shmdt(a) == 0);
    a = (char*)-1;                           // `b` is cleaned up below
    break;
  case DT_AFTER_RMID:
    shmctl(id, IPC_RMID, 0);
    ok = (shmdt(a) == 0);
    a = (char*)-1;
    break;
  }
  verdict(ok, t->expected);
  if(a != (char*)-1) shmdt(a);
  if(b != (char*)-1) shmdt(b);
  shmctl(id, IPC_RMID, 0);
}

//shmctl
enum {
  CTL_STAT_OK, CTL_STAT_NULL_BUF, CTL_STAT_BAD_ID, CTL_NEGATIVE_ID, CTL_BAD_CMD,
  CTL_STAT_NATTCH, CTL_STAT_SIZE, CTL_SET_OK, CTL_SET_STICKS,
  CTL_RMID_OK, CTL_RMID_TWICE, CTL_RMID_ATTACHED, CTL_RMID_DEST_FLAG,
  CTL_RMID_STILL_USABLE, CTL_RMID_THEN_DETACH, CTL_RMID_KEY_FREED
};

struct ctl_case {
  char testname[16];
  int  scenario;
  int  expected;
} ctl_cases[] = {
  { "shmctl.1",  CTL_STAT_OK,          EXPECT_OK },     // IPC_STAT on a valid id
  { "shmctl.2",  CTL_STAT_NULL_BUF,    EXPECT_FAIL },   // IPC_STAT with no buffer
  { "shmctl.3",  CTL_STAT_BAD_ID,      EXPECT_FAIL },   // unknown id
  { "shmctl.4",  CTL_NEGATIVE_ID,      EXPECT_FAIL },   // id -1
  { "shmctl.5",  CTL_BAD_CMD,          EXPECT_FAIL },   // command 99
  { "shmctl.6",  CTL_STAT_NATTCH,      EXPECT_OK },     // shm_nattch counts two attaches
  { "shmctl.7",  CTL_STAT_SIZE,        EXPECT_OK },     // shm_segsz and shm_npages are right
  { "shmctl.8",  CTL_SET_OK,           EXPECT_OK },     // IPC_SET succeeds
  { "shmctl.9",  CTL_SET_STICKS,       EXPECT_OK },     // ... and IPC_STAT then shows the new mode
  { "shmctl.10", CTL_RMID_OK,          EXPECT_OK },     // IPC_RMID on an unattached segment
  { "shmctl.11", CTL_RMID_TWICE,       EXPECT_FAIL },   // the segment is gone, so a second one fails
  { "shmctl.12", CTL_RMID_ATTACHED,    EXPECT_OK },     // IPC_RMID while attached succeeds
  { "shmctl.13", CTL_RMID_DEST_FLAG,   EXPECT_OK },     // ... and STAT then shows SHM_DEST
  { "shmctl.14", CTL_RMID_STILL_USABLE,EXPECT_OK },     // ... and the memory still works
  { "shmctl.15", CTL_RMID_THEN_DETACH, EXPECT_FAIL },   // after the last shmdt the id is dead
  { "shmctl.16", CTL_RMID_KEY_FREED,   EXPECT_OK },     // after RMID the same key makes a NEW segment
};

static void run_ctl(struct ctl_case *t) {
  int id = shmget(IPC_PRIVATE, PAGE + 1, 0640);   // 2 pages, mode 0640
  char *a = (char*)-1, *b = (char*)-1;
  struct shmid_ds ds;
  int ok = 0;

  strcpy(testname, t->testname);
  switch(t->scenario){
  case CTL_STAT_OK:
    ok = (shmctl(id, IPC_STAT, &ds) == 0);
    break;
  case CTL_STAT_NULL_BUF:
    ok = (shmctl(id, IPC_STAT, 0) == 0);
    break;
  case CTL_STAT_BAD_ID:
    ok = (shmctl(999999, IPC_STAT, &ds) == 0);
    break;
  case CTL_NEGATIVE_ID:
    ok = (shmctl(-1, IPC_STAT, &ds) == 0);
    break;
  case CTL_BAD_CMD:
    ok = (shmctl(id, 99, &ds) == 0);
    break;
  case CTL_STAT_NATTCH:
    a = shmat(id, 0, 0);
    b = shmat(id, 0, 0);
    ok = (shmctl(id, IPC_STAT, &ds) == 0 && ds.shm_nattch == 2);
    break;
  case CTL_STAT_SIZE:
    ok = (shmctl(id, IPC_STAT, &ds) == 0 && ds.shm_segsz == PAGE + 1 && ds.shm_npages == 2);
    break;
  case CTL_SET_OK:
    shmctl(id, IPC_STAT, &ds);
    ds.shm_perm.mode = 0600;
    ok = (shmctl(id, IPC_SET, &ds) == 0);
    break;
  case CTL_SET_STICKS:
    shmctl(id, IPC_STAT, &ds);
    ds.shm_perm.mode = 0600;
    shmctl(id, IPC_SET, &ds);
    ok = (shmctl(id, IPC_STAT, &ds) == 0 && (ds.shm_perm.mode & SHM_MODE_MASK) == 0600);
    break;
  case CTL_RMID_OK:
    ok = (shmctl(id, IPC_RMID, 0) == 0);
    break;
  case CTL_RMID_TWICE:
    shmctl(id, IPC_RMID, 0);
    ok = (shmctl(id, IPC_RMID, 0) == 0);     // the call under test
    break;
  case CTL_RMID_ATTACHED:
    a = shmat(id, 0, 0);
    ok = (shmctl(id, IPC_RMID, 0) == 0);
    break;
  case CTL_RMID_DEST_FLAG:
    a = shmat(id, 0, 0);
    shmctl(id, IPC_RMID, 0);
    ok = (shmctl(id, IPC_STAT, &ds) == 0 && (ds.shm_perm.mode & SHM_DEST) != 0);
    break;
  case CTL_RMID_STILL_USABLE:
    a = shmat(id, 0, 0);
    a[0] = 'x';
    shmctl(id, IPC_RMID, 0);
    ok = (a[0] == 'x');
    break;
  case CTL_RMID_THEN_DETACH:
    a = shmat(id, 0, 0);
    shmctl(id, IPC_RMID, 0);
    shmdt(a);
    a = (char*)-1;
    ok = (shmctl(id, IPC_STAT, &ds) == 0);   // the segment is destroyed: must fail
    break;
  case CTL_RMID_KEY_FREED: {
    int k = shmget(0x2001, PAGE, IPC_CREAT | 0666);
    shmctl(k, IPC_RMID, 0);
    int k2 = shmget(0x2001, PAGE, IPC_CREAT | IPC_EXCL | 0666);
    ok = (k2 >= 0 && k2 != k);
    if(k2 >= 0) shmctl(k2, IPC_RMID, 0);
    break;
  }
  }
  verdict(ok, t->expected);
  if(a != (char*)-1) shmdt(a);
  if(b != (char*)-1) shmdt(b);
  shmctl(id, IPC_RMID, 0);
}


#define NELEMS(x) ((int)(sizeof(x) / sizeof((x)[0])))
int main(){
    printf(1,"running tests of shmget\n");
    for(int i = 0; i < NELEMS(get_cases) ; i++)
      run_get(&get_cases[i]);
    printf(1, "running tests of shmat\n");
    for(int i   = 0; i < NELEMS(at_cases);i++) 
      run_at(&at_cases[i]);
    printf(1, "running tests of shmdt\n");
    for(int i = 0; i < NELEMS(dt_cases); i++) 
      run_dt(&dt_cases[i]);
    printf(1, "running cases of shmctl\n");
    for(int i = 0; i <NELEMS(ctl_cases); i++) 
      run_ctl(&ctl_cases[i]);

    printf(1, "%d tests, %d passed, %d failed\n", passed + failed, passed, failed);
    if(failed== 0) printf(1, "ALL PASS\n");
 
    exit();
}
