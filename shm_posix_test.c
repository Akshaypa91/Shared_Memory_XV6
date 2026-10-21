// shm_posix_test.c -- table-driven tests for POSIX shared memory:
// shm_open() and ftruncate().
//
// Same style as shm_table_test.c: every row is (name, scenario, expected) and
// the runner prints "<name> pass" or "<name> fail".
//   EXPECT_OK    the scenario must work
//   EXPECT_FAIL  the call under test must fail (-1)
//
// There is no shm_unlink yet, so every test removes what it created through
// the System V side: fstat() on a shm descriptor returns the object's id in
// st.ino, and shmctl(id, IPC_RMID, 0) deletes it.
//
// Run inside xv6:  shm_posix_test
#include "types.h"
#include "stat.h"
#include "user.h"
#include "fcntl.h"
#include "shm.h"

#define EXPECT_OK    1
#define EXPECT_FAIL -1

static char testname[16];
static int passed, failed;

// number of shared-memory objects that currently exist (System V or POSIX)
static int live(void) {
  struct shmid_ds d;
  int n = 0, i;
  for(i = 0; i < SHM_MAX; i++)
    if(shminfo(i, &d) >= 0) n++;
  return n;
}
static int live_before;       // objects that existed when the current row started
static void pass(void) { printf(1, "%s pass\n", testname); passed++; }
static void fail(void) { printf(1, "%s fail\n", testname); failed++; }

// `succeeded` is 1 if the scenario worked, 0 if the call under test failed.
// Every row must also leave no object behind (live() back to live_before).
static void verdict(int succeeded, int expected) {
  if(live() != live_before)
    fail();
  else if((succeeded && expected == EXPECT_OK) || (!succeeded && expected == EXPECT_FAIL))
    pass();
  else
    fail();
}

#define NELEMS(x) ((int)(sizeof(x) / sizeof((x)[0])))
#ifndef NOFILE
#define NOFILE 16
#endif
#define PAGE 4096
#define MAXLEN (SHM_MAX_PAGES * PAGE)

// ---- helpers --------------------------------------------------------------

// size in bytes of the object behind fd, -1 if fd is not a shm descriptor
static int size_of(int fd) {
  struct stat st;
  if(fstat(fd, &st) < 0) return -1;
  return st.size;
}

// System V id of the object behind fd, -1 on error
static int id_of(int fd) {
  struct stat st;
  if(fstat(fd, &st) < 0) return -1;
  return st.ino;
}

// close fd and delete its object
static void rmobj(int fd) {
  int id = id_of(fd);
  close(fd);
  if(id >= 0) shmctl(id, IPC_RMID, 0);
}

static int opened(int fd) { return fd >= 0; }

// ===========================================================================
// shm_open(name, oflag, mode)
// pre_name != 0 means an object with that name already exists.
// ===========================================================================
struct open_case {
  char testname[16];
  char *pre_name;
  char *name;
  int  oflag;
  int  expected;
} open_cases[] = {
  // creating
  { "open.1",  0,      "/p1", O_CREAT | O_RDWR,            EXPECT_OK },    // new name
  { "open.2",  0,      "/p2", O_RDWR,                      EXPECT_FAIL },  // missing, no O_CREAT
  { "open.3",  0,      "/p3", O_CREAT | O_EXCL | O_RDWR,   EXPECT_OK },    // EXCL on a new name
  { "open.4",  "/p4",  "/p4", O_CREAT | O_EXCL | O_RDWR,   EXPECT_FAIL },  // EXCL on existing
  { "open.5",  "/p5",  "/p5", O_RDWR,                      EXPECT_OK },    // open existing
  { "open.6",  "/p6",  "/p6", O_CREAT | O_RDWR,            EXPECT_OK },    // O_CREAT on existing = open
  { "open.7",  "/p7",  "/p7", O_RDONLY,                    EXPECT_OK },    // read-only open
  { "open.8",  0,      "/p8", O_CREAT | O_RDONLY,          EXPECT_OK },    // create read-only
  // access mode
  { "open.9",  "/p9",  "/p9", O_WRONLY,                    EXPECT_FAIL },  // POSIX: only RDONLY / RDWR
  // names
  { "open.10", 0,      "p10", O_CREAT | O_RDWR,            EXPECT_FAIL },  // no leading slash
  { "open.11", 0,      "/",   O_CREAT | O_RDWR,            EXPECT_FAIL },  // slash only
  { "open.12", 0,      "",    O_CREAT | O_RDWR,            EXPECT_FAIL },  // empty
  { "open.13", 0,      "/a/b",O_CREAT | O_RDWR,            EXPECT_FAIL },  // second slash
  { "open.14", 0,      "/123456789012345678901234567890", O_CREAT | O_RDWR, EXPECT_OK },   // 31 chars: longest
  { "open.15", 0,      "/1234567890123456789012345678901",O_CREAT | O_RDWR, EXPECT_FAIL },  // 32 chars: too long
};

static void run_open(struct open_case *t) {
  int pre = -1, fd, ok;
  strcpy(testname, t->testname);
  live_before = live();
  if(t->pre_name)
    pre = shm_open(t->pre_name, O_CREAT | O_RDWR, 0666);
  fd = shm_open(t->name, t->oflag, 0666);
  ok = opened(fd);
  if(fd >= 0)  rmobj(fd);
  if(pre >= 0) rmobj(pre);
  verdict(ok, t->expected);
}

// ===========================================================================
// ftruncate(fd, length)
// ===========================================================================
enum {
  FT_GROW, FT_ONE_BYTE, FT_ZERO, FT_NEGATIVE, FT_TOO_BIG, FT_MAX,
  FT_BAD_FD, FT_UNOPENED_FD, FT_READONLY, FT_REGULAR_FILE, FT_CONSOLE,
  FT_SHRINK, FT_SHRINK_ZERO, FT_SAME_SIZE, FT_DATA_KEPT, FT_ATTACHED,
  FT_ATTACHED_SAME, FT_ATTACH_EMPTY, FT_PERSISTS, FT_TWO_FDS, FT_FORK_FD,
  FT_RMID_FD_OPEN, FT_RMID_AFTER_CLOSE, FT_NO_LEAK, FT_TABLE_FULL, FT_FD_FULL
};

struct ft_case {
  char testname[16];
  int  scenario;
  int  expected;
} ft_cases[] = {
  { "ftrunc.1",  FT_GROW,            EXPECT_OK },    // 0 -> 4096, fstat shows 4096
  { "ftrunc.2",  FT_ONE_BYTE,        EXPECT_OK },    // 1 byte: size 1, one page behind it
  { "ftrunc.3",  FT_ZERO,            EXPECT_OK },    // length 0 on a new object
  { "ftrunc.4",  FT_NEGATIVE,        EXPECT_FAIL },  // length -1
  { "ftrunc.5",  FT_TOO_BIG,         EXPECT_FAIL },  // one byte above 64 KB
  { "ftrunc.6",  FT_MAX,             EXPECT_OK },    // exactly 64 KB
  { "ftrunc.7",  FT_BAD_FD,          EXPECT_FAIL },  // fd -1
  { "ftrunc.8",  FT_UNOPENED_FD,     EXPECT_FAIL },  // fd 15, not open
  { "ftrunc.9",  FT_READONLY,        EXPECT_FAIL },  // read-only descriptor
  { "ftrunc.10", FT_REGULAR_FILE,    EXPECT_FAIL },  // an ordinary file is not a shm object
  { "ftrunc.11", FT_CONSOLE,         EXPECT_FAIL },  // fd 1 (console)
  { "ftrunc.12", FT_SHRINK,          EXPECT_OK },    // 8192 -> 4096
  { "ftrunc.13", FT_SHRINK_ZERO,     EXPECT_OK },    // 8192 -> 0
  { "ftrunc.14", FT_SAME_SIZE,       EXPECT_OK },    // same size twice is fine
  { "ftrunc.15", FT_DATA_KEPT,       EXPECT_OK },    // growing keeps old bytes, new bytes are zero
  { "ftrunc.16", FT_ATTACHED,        EXPECT_FAIL },  // resize while attached is refused
  { "ftrunc.17", FT_ATTACHED_SAME,   EXPECT_OK },    // same size while attached is fine
  { "ftrunc.18", FT_ATTACH_EMPTY,    EXPECT_FAIL },  // shmat of a size-0 object fails
  { "ftrunc.19", FT_PERSISTS,        EXPECT_OK },    // close + reopen: object and size survive
  { "ftrunc.20", FT_TWO_FDS,         EXPECT_OK },    // two opens of one name are one object
  { "ftrunc.21", FT_FORK_FD,         EXPECT_OK },    // child resizes through the inherited fd
  { "ftrunc.22", FT_RMID_FD_OPEN,    EXPECT_OK },    // IPC_RMID with an fd open: object lives until close
  { "ftrunc.23", FT_RMID_AFTER_CLOSE,EXPECT_OK },    // close then IPC_RMID: pages come back
  { "ftrunc.24", FT_NO_LEAK,         EXPECT_OK },    // 100 grow/shrink/close cycles, no page lost
  { "open.16",   FT_TABLE_FULL,      EXPECT_OK },    // 16 objects fit, the 17th fails
  { "open.17",   FT_FD_FULL,         EXPECT_OK },    // runs out of descriptors cleanly
};

static void run_ft(struct ft_case *t) {
  int fd, fd2, id, ok = 0, i, before;
  char *p;

  strcpy(testname, t->testname);
  live_before = live();
  switch(t->scenario){

  case FT_GROW:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ok = (ftruncate(fd, PAGE) == 0 && size_of(fd) == PAGE);
    rmobj(fd);
    break;

  case FT_ONE_BYTE:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ok = (ftruncate(fd, 1) == 0 && size_of(fd) == 1);
    rmobj(fd);
    break;

  case FT_ZERO:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ok = (ftruncate(fd, 0) == 0 && size_of(fd) == 0);
    rmobj(fd);
    break;

  case FT_NEGATIVE:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ok = (ftruncate(fd, -1) == 0);
    rmobj(fd);
    break;

  case FT_TOO_BIG:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ok = (ftruncate(fd, MAXLEN + 1) == 0);
    rmobj(fd);
    break;

  case FT_MAX:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ok = (ftruncate(fd, MAXLEN) == 0 && size_of(fd) == MAXLEN);
    rmobj(fd);
    break;

  case FT_BAD_FD:
    ok = (ftruncate(-1, PAGE) == 0);
    break;

  case FT_UNOPENED_FD:
    ok = (ftruncate(15, PAGE) == 0);
    break;

  case FT_READONLY:
    fd2 = shm_open("/f", O_CREAT | O_RDWR, 0666);     // creator, keeps the object alive
    fd  = shm_open("/f", O_RDONLY, 0);
    ok = (ftruncate(fd, PAGE) == 0);
    close(fd);
    rmobj(fd2);
    break;

  case FT_REGULAR_FILE:
    fd = open("README", O_RDONLY);
    ok = (ftruncate(fd, PAGE) == 0);
    if(fd >= 0) close(fd);
    break;

  case FT_CONSOLE:
    ok = (ftruncate(1, PAGE) == 0);
    break;

  case FT_SHRINK:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, 2 * PAGE);
    ok = (ftruncate(fd, PAGE) == 0 && size_of(fd) == PAGE);
    rmobj(fd);
    break;

  case FT_SHRINK_ZERO:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, 2 * PAGE);
    ok = (ftruncate(fd, 0) == 0 && size_of(fd) == 0);
    rmobj(fd);
    break;

  case FT_SAME_SIZE:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ok = (ftruncate(fd, PAGE) == 0 && ftruncate(fd, PAGE) == 0 && size_of(fd) == PAGE);
    rmobj(fd);
    break;

  case FT_DATA_KEPT:                                   // read the object through System V shmat
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, PAGE);
    id = id_of(fd);
    p = shmat(id, 0, 0);
    p[0] = 'A'; p[PAGE - 1] = 'Z';
    shmdt(p);
    ok = (ftruncate(fd, 2 * PAGE) == 0);
    p = shmat(id, 0, 0);
    ok = ok && (p != (char*)-1) && p[0] == 'A' && p[PAGE - 1] == 'Z'
            && p[PAGE] == 0 && p[2 * PAGE - 1] == 0;   // new page is zero-filled
    if(p != (char*)-1) shmdt(p);
    rmobj(fd);
    break;

  case FT_ATTACHED:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, PAGE);
    id = id_of(fd);
    p = shmat(id, 0, 0);
    ok = (ftruncate(fd, 2 * PAGE) == 0);               // must be refused
    if(p != (char*)-1) shmdt(p);
    rmobj(fd);
    break;

  case FT_ATTACHED_SAME:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, PAGE);
    id = id_of(fd);
    p = shmat(id, 0, 0);
    ok = (ftruncate(fd, PAGE) == 0);                    // no change: allowed
    if(p != (char*)-1) shmdt(p);
    rmobj(fd);
    break;

  case FT_ATTACH_EMPTY:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);        // size 0
    p = shmat(id_of(fd), 0, 0);
    ok = (p != (char*)-1);
    if(p != (char*)-1) shmdt(p);
    rmobj(fd);
    break;

  case FT_PERSISTS:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, 3 * PAGE);
    id = id_of(fd);
    close(fd);                                          // last descriptor closed
    fd = shm_open("/f", O_RDWR, 0);                     // the object is still there
    ok = (fd >= 0 && size_of(fd) == 3 * PAGE && id_of(fd) == id);
    if(fd >= 0) rmobj(fd);
    break;

  case FT_TWO_FDS:
    fd  = shm_open("/f", O_CREAT | O_RDWR, 0666);
    fd2 = shm_open("/f", O_RDWR, 0);
    ftruncate(fd, 2 * PAGE);
    ok = (size_of(fd2) == 2 * PAGE && id_of(fd) == id_of(fd2));
    close(fd2);
    rmobj(fd);
    break;

  case FT_FORK_FD:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    if(fork() == 0){
      ftruncate(fd, 2 * PAGE);
      exit();
    }
    wait();
    ok = (size_of(fd) == 2 * PAGE);
    rmobj(fd);
    break;

  case FT_RMID_FD_OPEN:
    before = freepages();
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, 2 * PAGE);
    id = id_of(fd);
    shmctl(id, IPC_RMID, 0);                            // marked, but fd still open
    ok = (size_of(fd) == 2 * PAGE                       // still usable
          && shm_open("/f", O_RDWR, 0) < 0              // name is gone
          && freepages() == before - 2);                // pages still held
    close(fd);                                          // last reference: freed now
    ok = ok && (freepages() == before);
    break;

  case FT_RMID_AFTER_CLOSE:
    before = freepages();
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, 4 * PAGE);
    id = id_of(fd);
    close(fd);
    ok = (freepages() == before - 4);                   // closing alone frees nothing
    shmctl(id, IPC_RMID, 0);
    ok = ok && (freepages() == before);
    break;

  case FT_NO_LEAK:
    // warm up: the first use may allocate a page-table page
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666); ftruncate(fd, PAGE); rmobj(fd);
    before = freepages();
    for(i = 0; i < 100; i++){
      fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
      ftruncate(fd, 4 * PAGE);
      ftruncate(fd, PAGE);
      ftruncate(fd, 0);
      ftruncate(fd, 2 * PAGE);
      rmobj(fd);
    }
    ok = (freepages() == before);
    break;

  case FT_TABLE_FULL: {
    int ids[SHM_MAX];
    char nm[4];
    nm[0] = '/'; nm[2] = 0; nm[3] = 0;
    for(i = 0; i < SHM_MAX; i++){           // a process has too few fds to hold 16 open,
      nm[1] = 'a' + i;                      // so close each one; the object stays
      fd = shm_open(nm, O_CREAT | O_RDWR, 0666);
      ids[i] = (fd >= 0) ? id_of(fd) : -1;
      if(fd >= 0) close(fd);
    }
    nm[1] = 'a' + SHM_MAX;
    fd = shm_open(nm, O_CREAT | O_RDWR, 0666);
    ok = (fd < 0);                          // the 17th must fail
    if(fd >= 0) rmobj(fd);
    for(i = 0; i < SHM_MAX; i++) if(ids[i] >= 0) shmctl(ids[i], IPC_RMID, 0);
    fd = shm_open("/again", O_CREAT | O_RDWR, 0666);   // table usable again
    ok = ok && (fd >= 0);
    if(fd >= 0) rmobj(fd);
    break;
  }

  case FT_FD_FULL: {
    int fds[NOFILE], n = 0, last;
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, PAGE);
    id = id_of(fd);
    fds[n++] = fd;
    for(;;){
      last = shm_open("/f", O_RDWR, 0);
      if(last < 0) break;
      fds[n++] = last;
    }
    ok = (n > 1);                                       // several fds, then a clean failure
    before = freepages();
    for(i = 0; i < n; i++) close(fds[i]);
    shmctl(id, IPC_RMID, 0);                            // all closed: now destroyed
    ok = ok && (freepages() == before + 1);
    break;
  }

  default:
    break;
  }
  verdict(ok, t->expected);
}

int main(void) {
  int i;
  printf(1, "---- POSIX shared memory: shm_open / ftruncate ----\n");
  for(i = 0; i < NELEMS(open_cases); i++) run_open(&open_cases[i]);
  for(i = 0; i < NELEMS(ft_cases); i++)   run_ft(&ft_cases[i]);
  printf(1, "%d tests, %d passed, %d failed\n", passed + failed, passed, failed);
  if(failed == 0) printf(1, "ALL PASS\n");
  exit();
}
