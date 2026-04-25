#include <stdio.h>                                           
  #include <unistd.h>                                          
                                                               
  int counter = 0;                                             
                                                               
  int main()                                                   
  {                                                            
      while(1){                                                
          printf("tick %d\n", counter);
          counter++;
          sleep(1);
      }
      return 0;                               
  }       