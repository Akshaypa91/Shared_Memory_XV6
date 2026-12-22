#include "types.h"
#include "stat.h"
#include "user.h"
#include "shm.h"

int main(void) {
    int shmid;
    int pid;
    char *parent_addr;


    printf(1, "shmctl MULTI process tests:\n");
    shmid = shmget(100, 4096, 0666|IPC_CREAT);
    if(shmid < 0){
        printf(1, "shmget failed\n");
        exit();
    }
    printf(1, "created SHM: shmid = %d\n", shmid);

    parent_addr = shmat(shmid, 0, 0);
    if(parent_addr == (char *)-1){
        printf(1, "parent shmat failed\n");
        exit();
    }
    printf(1, "parent attached at VA = %x\n", parent_addr);
    *parent_addr = 'A';

    pid = fork();
    // if(pid < 0){
    //     printf(1, "fork failed\n");
    //     exit();
    // }
    if(pid == 0){
        char *child_addr;
        printf(1, "child attaching\n");
        child_addr = shmat(shmid, 0, 0);
        if(child_addr == (char *)-1){
            printf(1, "child shmat failed\n");
            exit();
        }

        printf(1, "child attached at VA = %x\n", child_addr);
        printf(1, "child read value = %c\n", *child_addr);

        sleep(20);

        printf(1, "child calling shmdt\n");
        if(shmdt(child_addr) < 0) {
            printf(1, "child shmdt failed\n");
        }
        else {
            printf(1, "child shmdt successful\n");
        }
        exit();
    }

    //Give the child time to attach
    sleep(5);
    //Parent and child should both be attached here
    printf(1, "parent calling shmctl(IPC_RMID)\n");
    if(shmctl(shmid, IPC_RMID, 0) < 0){
        printf(1, "parent shmctl failed\n");
        exit();
    }
    printf(1, "parent shmctl successful\n");
    printf(1, "segment marked for deletion while processes are attached\n");
    
    wait();

    printf(1, "parent calling shmdt\n");
    if(shmdt(parent_addr) < 0) {
        printf(1, "parent shmdt failed\n");
    }
    else {
        printf(1, "parent shmdt successful\n");
    }

    printf(1, "multi-process test complete\n");
    exit();
}