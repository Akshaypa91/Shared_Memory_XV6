//ipcrm -m <shmid> -> remove a shared-memory segment (IPC_RMID)
#include "types.h"
#include "stat.h"
#include "user.h"
#include "shm.h"

int main(int argc, char *argv[]) {
  if(argc != 3 || strcmp(argv[1], "-m") != 0){
    printf(2, "usage: ipcrm -m <shmid>\n");
    exit();
  }
  if(shmctl(atoi(argv[2]), IPC_RMID, 0) < 0){
    printf(2, "ipcrm: invalid shmid %s\n", argv[2]);
    exit();
  }
  printf(1, "removed shmid %s\n", argv[2]);
  exit();
}