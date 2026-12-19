#ifndef H_IRIS_MEM
#define H_IRIS_MEM

#include "iris/typedef.h"

#include <stdlib.h>

#define Iris_ArrayNew(array, ncap) do {            \
  array.buff = malloc(ncap * sizeof(*array.buff)); \
  array.cap = ncap;                                \
  array.len = 0;                                   \
} while(0)
#define Iris_ArrayRealloc(array, ncap) do {                     \
  array.buff = realloc(array.buff, ncap * sizeof(*array.buff)); \
  array.cap = ncap;                                             \
} while(0)
#define Iris_ArrayFree(array) do { \
  array.len = 0;                   \
  array.cap = 0;                   \
  free(array.buff);                \
} while(0)
#define Iris_ArrayLen(array)        (sizeof(array) / sizeof(array[0]));
#define Iris_ArrayHasCap(array)     (array.len + 1 <= array.cap)
#define Iris_ArrayAt(array, index)  (index >= array.len ? null : &array.buff[index])
#define Iris_ArrayAtBack(array)     (array.len == 0 ? null : &array.buff[array.len - 1])
#define Iris_ArrayPush(array, data) do {                                \
  if(!Iris_ArrayHasCap(array)) Iris_ArrayRealloc(array, array.cap * 2); \
  if(array.buff) array.buff[array.len++] = data;                        \
} while(0)

typedef struct Iris_Arena
{
  ptr_t   buff;
  size_t  allocated;
  size_t  used;

  struct Iris_Arena* next;
  struct Iris_Arena* tail;
} Iris_Arena;

Iris_Arena* Iris_ArenaNew(size_t size);
ptr_t       Iris_ArenaAlloc(Iris_Arena* arena, size_t size);
void_t      Iris_ArenaFree(Iris_Arena* arena);

#endif
