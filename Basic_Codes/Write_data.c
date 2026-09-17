#include <stdio.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <string.h>

int main() {
    int shmid = shmget(9112, 2048, 0666 | IPC_CREAT);
    char *ptr = shmat(shmid, NULL, 0);

    strcpy(ptr, "Hello World");
    printf("Data written: %s\n", ptr);
    return 0;
}