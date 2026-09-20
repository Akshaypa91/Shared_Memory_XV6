#include "types.h"
#include "stat.h"
#include "user.h"

int main(void){
    // int id = shmget(100, 4096, 0666);
    // printf(1, "shmid = %d\n", id);

    // int id1 = shmget(100, 4096, 0666);
    // int id2 = shmget(100, 4096, 0666);
    // printf(1, "id1 = %d\n", id1);
    // printf(1, "id2 = %d\n", id2);

    int id1 = shmget(100, 4096, 0666);
    int id2 = shmget(200, 4096, 0666);
    printf(1, "id1 = %d\n", id1);
    printf(1, "id2 = %d\n", id2);

    exit();
}