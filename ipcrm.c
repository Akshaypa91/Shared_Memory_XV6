//ipcrm -m <shmid> -> remove a shared-memory segment (IPC_RMID)
//segment remove karta hai
#include "types.h"
#include "stat.h"
#include "user.h"
#include "shm.h"

int main(int argc, char *argv[]) {
  if(argc != 3 || strcmp(argv[1], "-m") != 0){
    printf(2, "Format-> ipcrm -m <shmid>\n");
    exit();
  }

  //argv[2] me segment ID text ke form hai, text to integer using atoi
  if(shmctl(atoi(argv[2]), IPC_RMID, 0) < 0){ //0 buffer argum.. hai.IPC_RMID ko information buffer ki zaroorat nahi hai
    printf(2, "ipcrm-> invalid shmid %s\n", argv[2]);
    exit();
  }

  printf(1, "removed shmid %s\n", argv[2]);
  exit();
}