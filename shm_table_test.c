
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




#define NELEMS(x) ((int)(sizeof(x) / sizeof((x)[0])))
int main(){
    printf(1,"running tests of shmget\n");
    for(int i = 0; i < NELEMS(get_cases) ; i++)
        run_get(&get_cases[i]);


    exit();
}
