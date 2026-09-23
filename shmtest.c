#include "types.h"
#include "stat.h"
#include "user.h"

int main(void) {
    int id;
    char *addr;

    printf(1, "Creating shared memory...\n");

    id = shmget(100, 4096, 0666);
    printf(1, "shmid = %d\n", id);

    if(id < 0){
        printf(1, "shmget failed\n");
        exit();
    }

    printf(1, "Attaching shared memory...\n");

    addr = shmat(id, 0, 0);
    printf(1, "address = %x\n", addr);

    if(addr == (char*)-1){
        printf(1, "shmat failed\n");
        exit();
    }

    printf(1, "Writing to shared memory...\n");

    addr[0] = 'A';

    printf(1, "Reading value = %c\n", addr[0]);

    printf(1, "Detaching shared memory...\n");

    int ret = shmdt(addr);

    printf(1, "shmdt return = %d\n", ret);

    if(ret < 0){
        printf(1, "shmdt failed\n");
        exit();
    }

    printf(1, "shmdt successful\n");

    exit();
}