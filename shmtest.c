#include "types.h"
#include "stat.h"
#include "user.h"

int main(void) {
    printf(1, "Testing shmegt\n");

    int id1 = shmget(100, 4096, 01000);
    printf(1, "First shmget: %d\n", id1);

    int id2 = shmget(100, 4096, 01000);
    printf(1, "Second shmget: %d\n", id2);

    if(id1 == id2) {
        printf(1, "PASS: same key returns same ID\n");
    }
    else {
        printf(1, "FAIL: IDs are different\n");
    }
    exit();
}