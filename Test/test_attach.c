#include <stdio.h>
#include <unistd.h>

int main()
{
    int counter = 0;
    while(1){
        printf("tick %d\n", counter);
        counter++;
        sleep(1);
    }
    return 0;
}
