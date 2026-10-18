#include "types.h"
#include "stat.h"
#include "user.h"
#include "shm.h"

int
main(void)
{
    int shmid;
    char *addr;

    printf(1, "creating shared memory\n");

    shmid = shmget(100, 4096, 0666|IPC_CREAT);

    printf(1, "shmid = %d\n", shmid);

    if(shmid < 0){
        printf(1, "shmget failed\n");
        exit();
    }

    printf(1, "calling shmat\n");

    addr = shmat(shmid, 0, 0);

    printf(1, "returned address = %x\n", addr);

    if(addr == (char*)-1){
        printf(1, "shmat failed\n");
        exit();
    }

    printf(1, "writing to shared memory\n");

    addr[0] = 'A';

    printf(1, "reading from shared memory: %c\n", addr[0]);

    exit();
}