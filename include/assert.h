#ifndef __assert_h
#define __assert_h

// Assert macro definition for Virt16 architecture.
// If the expression `e` evaluates to false, it prints an assertion failure message
#define assert(e) \
  do { \
    if (!(e)) { \
      printf("Assertion failed: %s, file %s, line %d\n", #e, __FILE__, __LINE__); \
      asm("HLT"); \
    } \
  } while (0)

#endif 
