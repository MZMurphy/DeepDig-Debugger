#include <stdio.h>

int main() {
    setvbuf(stdout, NULL, _IONBF, 0);                                                                        
    printf("Hello, world! :)\n");
    printf("I'm a cute little test program!\n");
    printf("Debug me gently please~\n");
    return 0;
}
