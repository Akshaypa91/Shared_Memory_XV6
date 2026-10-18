#include "types.h"
#include "stat.h"
#include "user.h"

#include "shm.h"

int main(void){
    int shmid;
    char *addr;


    printf(1, "chmctl attached tests:\n");
    shmid = shmget(100, 4096, 0666|IPC_CREAT);

    if(shmid < 0){
        printf(1, "shmget failed\n");
        exit();
    }

    printf(1, "created SHM: shmid = %d\n", shmid);
    addr = shmat(shmid, 0, 0);
    if(addr == (char *)-1){
        printf(1, "shmat failed\n");
        exit();
    }

    printf(1, "attached at VA = %x\n", addr);
    *addr = 'A';
    printf(1, "shared memory value = %c\n", *addr);
    printf(1, "calling shmctl(IPC_RMID)\n");

    if(shmctl(shmid, IPC_RMID, 0) < 0){
        printf(1, "shmctl failed\n");
        exit();
    }   
    printf(1, "shmctl successful\n");
    printf(1, "segment marked for deletion\n");

/*
 * The segment is still attached here.
 * Physical pages should not be freed yet.
 */

    printf(1, "calling shmdt\n");
    if(shmdt(addr) < 0){
        printf(1, "shmdt failed\n");
        exit();
    }
    printf(1, "shmdt successful\n");
    printf(1, "segment can now be completely deleted\n");

    exit();
}
