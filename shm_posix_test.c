// Tests for POSIX shared memory: shm_open() and ftruncate()
// Each test prints pass/fail. EXPECT_FAIL means the call should return -1
// shm_unlink() is not implemented, so cleanup uses the system v ID from fstat()

#include "types.h"
#include "stat.h"
#include "user.h"
#include "fcntl.h"
#include "shm.h"

#define EXPECT_OK 1
#define EXPECT_FAIL -1

static char testname[16];
static int passed, failed;

//count the shared-memory objects currently in use
static int live(void) {
  struct shmid_ds d;
  int n = 0, i;
  for(i = 0; i < SHM_MAX; i++) {
    if(shminfo(i, &d) >= 0) n++;
  }
  return n;
}
static int live_before; //no. of shared memory obj present before the curr test

//print and cnt a successful test
static void pass(void) {
  printf(1, "%s pass\n", testname);
  passed++; 
}

//print and count a failed test
static void fail(void) {
  printf(1, "%s fail\n", testname);
  failed++;
}

// Check the result and ensure the test did not leak a shared memory object
// Compare the actual result with the expected result and detect leaked objects
static void verdict(int succeeded, int expected) {
  if(live() != live_before) {
    fail();
  }
  else if((succeeded && expected == EXPECT_OK) || (!succeeded && expected == EXPECT_FAIL)) {
    pass();
  }
  else {
    fail();
  }
}

#define NELEMS(x) ((int)(sizeof(x) / sizeof((x)[0])))
#ifndef NOFILE
#define NOFILE 16
#endif
#define PAGE 4096
#define MAXLEN (SHM_MAX_PAGES * PAGE)

//return the object size or -1 if the descriptor is invalid
//Use fstat() to obtain the size associated with a shared memory descriptor
static int size_of(int fd) {
  struct stat st;
  if(fstat(fd, &st) < 0) return -1;
  return st.size;
}

//Read the sys v shared memory ID from the descriptor metadata
//obtain the system V shared memory ID from the descriptors stat info
static int id_of(int fd) {
  struct stat st;
  if(fstat(fd, &st) < 0) return -1;
  return st.ino;
}

//close the descriptor and request removal of its shared-memory object
//close the descriptor and remove its segment when a valid ID is available
static void rmobj(int fd) {
  int id = id_of(fd);
  close(fd);
  if(id >= 0) {
    shmctl(id, IPC_RMID, 0);
  }
}

static int opened(int fd) {
  return fd >= 0;
}

// Test cases for shm_open()
//if pre_name is provided, create that object before running the test

//run one shm_open() test, clean up its objects, and check the expected result
static void run_open(char *name, char *pre_name, char *object_name, int flags, int expected) {
  int pre = -1;
  int fd;
  int ok;
  strcpy(testname, name);
  live_before = live();

  if(pre_name){
    pre = shm_open(pre_name, O_CREAT | O_RDWR, 0666);
  }

  fd = shm_open(object_name, flags, 0666);
  ok = opened(fd);

  if(fd >= 0){
    rmobj(fd);
  }

  if(pre >= 0) {
    rmobj(pre);
  }

  verdict(ok, expected);
}

//Test scenarios for ftruncate()
enum {
  FT_GROW, FT_ONE_BYTE, FT_ZERO, FT_NEGATIVE, FT_TOO_BIG, FT_MAX,
  FT_BAD_FD, FT_UNOPENED_FD, FT_READONLY, FT_REGULAR_FILE, FT_CONSOLE,
  FT_SHRINK, FT_SHRINK_ZERO, FT_SAME_SIZE, FT_DATA_KEPT, FT_ATTACHED,
  FT_ATTACHED_SAME, FT_ATTACH_EMPTY, FT_PERSISTS, FT_TWO_FDS, FT_FORK_FD,
  FT_RMID_FD_OPEN, FT_RMID_AFTER_CLOSE, FT_NO_LEAK, FT_TABLE_FULL, FT_FD_FULL
};

// run one ftruncate() scenario selected by the scenario value
static void run_ft(char *name, int scenario, int expected) {
  int fd, fd2, id;
  int ok = 0;
  int i, before;
  char *p;

  strcpy(testname, name);
  live_before = live();
  switch(scenario){

  case FT_GROW: //grow an object to one page and verify its size
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ok = (ftruncate(fd, PAGE) == 0 && size_of(fd) == PAGE);
    rmobj(fd);
    break;

  case FT_ONE_BYTE: //verify that an object can be resized to one byte
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ok = (ftruncate(fd, 1) == 0 && size_of(fd) == 1);
    rmobj(fd);
    break;

  //verify that an object can have a size of zero
  case FT_ZERO:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ok = (ftruncate(fd, 0) == 0 && size_of(fd) == 0);
    rmobj(fd);
    break;

  case FT_NEGATIVE: //a -ve size should be rejected
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ok = (ftruncate(fd, -1) == 0);
    rmobj(fd);
    break;

  case FT_TOO_BIG: //a size above the supported maximum should be rejected
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ok = (ftruncate(fd, MAXLEN + 1) == 0);
    rmobj(fd);
    break;

  //Verify that the maximum supported size is accepted
  case FT_MAX:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ok = (ftruncate(fd, MAXLEN) == 0 && size_of(fd) == MAXLEN);
    rmobj(fd);
    break;

  case FT_BAD_FD: // An invalid descriptor should be rejected.
    ok = (ftruncate(-1, PAGE) == 0);
    break;

  //a descriptor that is not open should be rejected.
  case FT_UNOPENED_FD:
    ok = (ftruncate(15, PAGE) == 0);
    break;

  //resizing through a read only descriptor should fail
  case FT_READONLY:
    fd2 = shm_open("/f", O_CREAT | O_RDWR, 0666);// creator, keeps the object alive
    fd  = shm_open("/f", O_RDONLY, 0);
    ok = (ftruncate(fd, PAGE) == 0);
    close(fd);
    rmobj(fd2);
    break;

  case FT_REGULAR_FILE: //check that regular files are rejected by this implementation
    fd = open("README", O_RDONLY);
    ok = (ftruncate(fd, PAGE) == 0);
    if(fd >= 0) close(fd);
    break;

  case FT_CONSOLE: //Check that the console descriptor cannot be resized
    ok = (ftruncate(1, PAGE) == 0);
    break;

  case FT_SHRINK: //shrink a two page object to one page
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, 2 * PAGE);
    ok = (ftruncate(fd, PAGE) == 0 && size_of(fd) == PAGE);
    rmobj(fd);
    break;

  case FT_SHRINK_ZERO: //shrink an object to zero bytes
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, 2 * PAGE);
    ok = (ftruncate(fd, 0) == 0 && size_of(fd) == 0);
    rmobj(fd);
    break;

  case FT_SAME_SIZE: //resizing to the current size should succeed
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ok = (ftruncate(fd, PAGE) == 0 && ftruncate(fd, PAGE) == 0 && size_of(fd) == PAGE);
    rmobj(fd);
    break;

  //Existing data should survive growth, and newly allocated memory should be zeroed
  //Check that existing data survives a resize
  case FT_DATA_KEPT:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, PAGE);
    id = id_of(fd);
    p = shmat(id, 0, 0);
    p[0] = 'A'; p[PAGE - 1] = 'Z';
    shmdt(p);
    ok = (ftruncate(fd, 2 * PAGE) == 0);
    p = shmat(id, 0, 0);
    //Newly allocated memory should be zeroed
    ok = ok && (p != (char*)-1) && p[0] == 'A' && p[PAGE - 1] == 'Z' && p[PAGE] == 0 && p[2 * PAGE - 1] == 0;
    if(p != (char*)-1) shmdt(p);
    rmobj(fd);
    break;

  //changing the page count while attached is expected to fail
  case FT_ATTACHED:
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, PAGE);
    id = id_of(fd);
    p = shmat(id, 0, 0);
    ok = (ftruncate(fd, 2 * PAGE) == 0); //Resizing to a different page count should fail while attached
    if(p != (char*)-1) shmdt(p);
    rmobj(fd);
    break;

  case FT_ATTACHED_SAME: //keeping the same size while attached is allowed
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, PAGE);
    id = id_of(fd);
    p = shmat(id, 0, 0);
    ok = (ftruncate(fd, PAGE) == 0);//keeping the same size is allowed while attached
    if(p != (char*)-1) {
      shmdt(p);
    }
    rmobj(fd);
    break;

  case FT_ATTACH_EMPTY: //attaching a zero-sized object should fail
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);//a zero-sized object cannot be attached
    p = shmat(id_of(fd), 0, 0);
    ok = (p != (char*)-1);
    if(p != (char*)-1) shmdt(p);
    rmobj(fd);
    break;

  case FT_PERSISTS: //closing a descriptor should not remove the named object.
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, 3 * PAGE);
    id = id_of(fd);
    close(fd);//closing the descriptor should not remove the named object
    fd = shm_open("/f", O_RDWR, 0);// Reopen the same object and check its size and ID
    ok = (fd >= 0 && size_of(fd) == 3 * PAGE && id_of(fd) == id);
    if(fd >= 0) {
      rmobj(fd);
    }
    break;

  //Two descriptors for the same name should refer to the same object
  case FT_TWO_FDS:
    fd  = shm_open("/f", O_CREAT | O_RDWR, 0666);
    fd2 = shm_open("/f", O_RDWR, 0);
    ftruncate(fd, 2 * PAGE);
    ok = (size_of(fd2) == 2 * PAGE && id_of(fd) == id_of(fd2));
    close(fd2);
    rmobj(fd);
    break;

  //A child process should be able to resize the inherited descriptor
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

  //The object should remain usable while its descriptor is open after IPC_RMID
  case FT_RMID_FD_OPEN:
    before = freepages();
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, 2 * PAGE);
    id = id_of(fd);
    shmctl(id, IPC_RMID, 0); //The object stays alive while its descriptor is open.
    ok = (size_of(fd) == 2 * PAGE //The open descriptor should still work.
          && shm_open("/f", O_RDWR, 0) < 0 //It should no longer be available by name.
          && freepages() == before - 2); //Its pages should not be freed yet.
    close(fd);//Closing the last descriptor should free the pages.
    ok = ok && (freepages() == before);
    break;

  //Closing alone should not remove the object; IPC_RMID should free it
  case FT_RMID_AFTER_CLOSE:
    before = freepages();
    fd = shm_open("/f", O_CREAT | O_RDWR, 0666);
    ftruncate(fd, 4 * PAGE);
    id = id_of(fd);
    close(fd);
    ok = (freepages() == before - 4);//Closing alone should not free the object
    shmctl(id, IPC_RMID, 0);
    ok = ok && (freepages() == before);
    break;

   //Repeated resizing and cleanup should not leak physical pages
  case FT_NO_LEAK:
    //Warm up first because the initial call may allocate a page table page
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

  //Creating more named objects than the table supports should fail
  case FT_TABLE_FULL:
    int ids[SHM_MAX];
    char nm[4];
    nm[0] = '/'; nm[2] = 0; nm[3] = 0;
    for(i = 0; i < SHM_MAX; i++){ //a process has too few fds to hold 16 open,
      nm[1] = 'a' + i; //so close each one; the object stays
      fd = shm_open(nm, O_CREAT | O_RDWR, 0666);
      ids[i] = (fd >= 0) ? id_of(fd) : -1;
      if(fd >= 0) close(fd);
    }
    nm[1] = 'a' + SHM_MAX;
    fd = shm_open(nm, O_CREAT | O_RDWR, 0666);
    ok = (fd < 0); //Creating one more object than the table allows should fail
    if(fd >= 0) {
      rmobj(fd);
    }

    for(i = 0; i < SHM_MAX; i++) {
      if(ids[i] >= 0) {
        shmctl(ids[i], IPC_RMID, 0);
      }
    }

    fd = shm_open("/again", O_CREAT | O_RDWR, 0666);//The table should work again after cleanup
    ok = ok && (fd >= 0);

    if(fd >= 0) {
      rmobj(fd);
    }
    break;

  //opening should fail cleanly when the process runs out of descriptors
  case FT_FD_FULL:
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

    ok = (n > 1);//Opening should fail cleanly once descriptors run out.
    before = freepages();

    for(i = 0; i < n; i++) {
      close(fds[i]);
    }

    shmctl(id, IPC_RMID, 0);//all closed now destroyed
    ok = ok && (freepages() == before + 1);
    break;

  default:
    break;
  }
  verdict(ok, expected);
}

//Entry point-> execute the tests and print a summary
int main(void) {
  printf(1, "POSIX shared memory: shm_open / ftruncate\n");

  // Run tests for shm_open() names, flags, and error handling.
  run_open("open.1", 0, "/p1", O_CREAT | O_RDWR, EXPECT_OK);
  run_open("open.2", 0, "/p2", O_RDWR, EXPECT_FAIL);
  run_open("open.3", 0, "/p3", O_CREAT | O_EXCL | O_RDWR, EXPECT_OK);
  run_open("open.4", "/p4", "/p4", O_CREAT | O_EXCL | O_RDWR, EXPECT_FAIL);
  run_open("open.5", "/p5", "/p5", O_RDWR, EXPECT_OK);
  run_open("open.6", "/p6", "/p6", O_CREAT | O_RDWR, EXPECT_OK);
  run_open("open.7", "/p7", "/p7", O_RDONLY, EXPECT_OK);
  run_open("open.8", 0, "/p8", O_CREAT | O_RDONLY, EXPECT_OK);
  run_open("open.9", "/p9", "/p9", O_WRONLY, EXPECT_FAIL);
  run_open("open.10", 0, "p10", O_CREAT | O_RDWR, EXPECT_FAIL);
  run_open("open.11", 0, "/", O_CREAT | O_RDWR, EXPECT_FAIL);
  run_open("open.12", 0, "", O_CREAT | O_RDWR, EXPECT_FAIL);
  run_open("open.13", 0, "/a/b", O_CREAT | O_RDWR, EXPECT_FAIL);
  run_open("open.14", 0, "/123456789012345678901234567890", O_CREAT | O_RDWR, EXPECT_OK);
  run_open("open.15", 0, "/1234567890123456789012345678901", O_CREAT | O_RDWR, EXPECT_FAIL);

  //Run tests for ftruncate() sizes, descriptors, lifetime, and resource limits
  run_ft("ftrunc.1", FT_GROW, EXPECT_OK);
  run_ft("ftrunc.2", FT_ONE_BYTE, EXPECT_OK);
  run_ft("ftrunc.3", FT_ZERO, EXPECT_OK);
  run_ft("ftrunc.4", FT_NEGATIVE, EXPECT_FAIL);
  run_ft("ftrunc.5", FT_TOO_BIG, EXPECT_FAIL);
  run_ft("ftrunc.6", FT_MAX, EXPECT_OK);
  run_ft("ftrunc.7", FT_BAD_FD, EXPECT_FAIL);
  run_ft("ftrunc.8", FT_UNOPENED_FD, EXPECT_FAIL);
  run_ft("ftrunc.9", FT_READONLY, EXPECT_FAIL);
  run_ft("ftrunc.10", FT_REGULAR_FILE, EXPECT_FAIL);
  run_ft("ftrunc.11", FT_CONSOLE, EXPECT_FAIL);
  run_ft("ftrunc.12", FT_SHRINK, EXPECT_OK);
  run_ft("ftrunc.13", FT_SHRINK_ZERO, EXPECT_OK);
  run_ft("ftrunc.14", FT_SAME_SIZE, EXPECT_OK);
  run_ft("ftrunc.15", FT_DATA_KEPT, EXPECT_OK);
  run_ft("ftrunc.16", FT_ATTACHED, EXPECT_FAIL);
  run_ft("ftrunc.17", FT_ATTACHED_SAME, EXPECT_OK);
  run_ft("ftrunc.18", FT_ATTACH_EMPTY, EXPECT_FAIL);
  run_ft("ftrunc.19", FT_PERSISTS, EXPECT_OK);
  run_ft("ftrunc.20", FT_TWO_FDS, EXPECT_OK);
  run_ft("ftrunc.21", FT_FORK_FD, EXPECT_OK);
  run_ft("ftrunc.22", FT_RMID_FD_OPEN, EXPECT_OK);
  run_ft("ftrunc.23", FT_RMID_AFTER_CLOSE, EXPECT_OK);
  run_ft("ftrunc.24", FT_NO_LEAK, EXPECT_OK);
  run_ft("open.16", FT_TABLE_FULL, EXPECT_OK);
  run_ft("open.17", FT_FD_FULL, EXPECT_OK);

  printf(1, "%d tests, %d passed, %d failed\n", passed + failed, passed, failed);
  
  if(failed == 0) {
    printf(1, "ALL PASS\n");
  }
  exit();
}