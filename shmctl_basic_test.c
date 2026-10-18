#include "types.h"
#include "stat.h"
#include "user.h"

#include "shm.h"

int
main(void) {
    int shmid;
    printf(1, "Basic shmctl tests:\n");
    shmid = shmget(100, 4096, 0666|IPC_CREAT);
    if(shmid < 0){
        printf(1, "shmget failed\n");
        exit();
    }

    printf(1, "created SHM: shmid = %d\n", shmid);
    printf(1, "calling shmctl(IPC_RMID)\n");
    if(shmctl(shmid, IPC_RMID, 0) < 0){
        printf(1, "shmctl failed\n");
        exit();
    }
    printf(1, "shmctl successful\n");
    printf(1, "segment deleted because refcnt = 0\n");
    exit();
}
