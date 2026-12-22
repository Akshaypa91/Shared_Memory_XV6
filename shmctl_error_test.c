#include "types.h"
#include "stat.h"
#include "user.h"

#include "shm.h"

int main(void){
int shmid;

    printf(1, "shmctl error cases:\n");
    //test invalid shmid.
    printf(1, "testing invalid shmid\n");
    if(shmctl(999, IPC_RMID, 0) < 0) {
        printf(1, "invalid shmid correctly rejected\n");
    }
    else {
        printf(1, "ERROR: invalid shmid accepted\n");
    }

    //Create a valid segment for the invalid-command test.
    shmid = shmget(200, 4096, 0666|IPC_CREAT);

    if(shmid < 0){
        printf(1, "shmget failed\n");
        exit();
    }
    printf(1, "created SHM: shmid = %d\n", shmid);

    // Test invalid command.
    printf(1, "testing invalid command\n");
    if(shmctl(shmid, 999, 0) < 0) {
        printf(1, "invalid command correctly rejected\n");
    }
    else {
        printf(1, "ERROR: invalid command accepted\n");
    }

    //clean up the valid segment.
    if(shmctl(shmid, IPC_RMID, 0) < 0) {
        printf(1, "cleanup failed\n");
    }
    else {
        printf(1, "cleanup successful\n");
    }
    exit();
}