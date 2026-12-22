#include "types.h"
#include "stat.h"
#include "user.h"
#include "shm.h"

int main(void){

    write(1, "Creating shared memory\n", 24);
    int id = shmget(100, 4096, 0666|IPC_CREAT);
    printf(1, "shmid: %d\n", id);

    if(id < 0){
        // printf(1, "shmget failed\n");
        write(1, "shmget failed\n", 15);
        exit();
    }
    printf(1, "Attaching shared memory\n");

    char *addr = shmat(id, 0, 0);
    printf(1, "address = %x\n", addr);

    if(addr == (char*)-1){
        printf(1, "shmat failed\n");
        exit();
    }
    printf(1, "Writing to shared memory\n");

    addr[0] = 'A';
    printf(1, "Reading value: %c\n", addr[0]);

    printf(1, "Detaching shared memory\n");
    int ret = shmdt(addr);
    printf(1, "first shmdt return: %d\n", ret);
    if(ret < 0){
        printf(1, "first shmdt failed\n");
        exit();
    }
    printf(1, "First shmdt successful\n");

    printf(1, "Trying to detach again\n");
    ret = shmdt(addr);
    printf(1, "second shmdt return: %d\n", ret);
    if(ret < 0) {
        printf(1, "Second shmdt correctly failed\n");
    }
    else {
        printf(1, "Error second shmdt failed\n");
    }
    printf(1, "Test completed\n");

    exit();
}