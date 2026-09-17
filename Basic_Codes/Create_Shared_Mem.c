#include <stdio.h>
#include <sys/ipc.h>
#include <sys/shm.h>

int main() {
    int key = 9112;
    int shmid = shmget(key, 2048, 0666); //IPC_CREAT create if not present
    printf("Shared Memory ID: %d\n", shmid);
    return 0;
}