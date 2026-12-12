#ifndef H_IRIS_MEM
#define H_IRIS_MEM

#include "iris/typedef.h"

#include <stdlib.h>

#define Iris_ArrayNew($array, $cap) do {                          \
  ($array).buff = malloc((((u64_t)$cap) * sizeof(*($array).buff))); \
  ($array).cap = $cap;                                            \
  ($array).len = 0;                                               \
} while(0)
#define Iris_ArrayRealloc($array, $cap) do {                                         \
  ($array).buff = realloc(($array).buff, (u64_t)($cap) * sizeof(*($array).buff)); \
  ($array).cap = $cap;                                                              \
} while(0)
#define Iris_ArrayFree($array) do { \
  ($array).len = 0;                 \
  ($array).cap = 0;                 \
  free(($array).buff);              \
} while(0)
#define Iris_ArrayLen($array)         (sizeof(($array)) / sizeof(($array[0])));
#define Iris_ArrayHasCap($array)      ((($array).len + 1) <= ($array).cap)
#define Iris_ArrayAt($array, $index)  ((($index >= ($array).len)) ? null : &(($array).buff[$index]))
#define Iris_ArrayAtBack($array)      (($array).len == 0 ? null : &(($array).buff[($array).len - 1]))
#define Iris_ArrayPush($array, $data) do {                                   \
  if(!Iris_ArrayHasCap($array)) Iris_ArrayRealloc($array, ($array).cap * 2); \
  if(($array).buff) ($array).buff[($array).len++] = $data;                   \
} while(0)

#define Iris_ListNew($list, $buff, $cap) do { \
  ($list)->buff = $buff;                      \
  ($list)->cap = $cap;                        \
  ($list)->len = 0;                           \
  ($list)->next = null;                       \
  ($list)->tail = $list;                      \
} while(0)
#define Iris_ListRealloc($list, $next, $cap) do { \
  ($list)->tail->next = $next;                    \
  ($list)->tail = $next;                          \
  ($list)->cap = $cap;                            \
  ($list)->len = 0;                               \
} while(0)
#define Iris_ListLen($list)             (sizeof(($list)->tail) / sizeof(*($list)->tail));
#define Iris_ListHasCap($list)          ((($list)->tail->len + 1) <= ($list)->tail->cap)
#define Iris_ListAt($list, $index)      ((($index >= ($list)->tail->len)) ? null : &(($list)->tail->buff[$index]))
#define Iris_ListAtBack($list)          (&(($list)->tail->buff[($list)->tail->len == 0 ? 0 : ($list)->tail->len - 1]))
#define Iris_ListPush($list, $data)     do { ($list)->tail->buff[($list)->tail->len++] = $data; } while(0)
#define Iris_ListIter($Arr, $it, $list) for($Arr* tmp = ($list)->tail; (tmp = tmp->tail); tmp) { for(size_t i = 0; i < tmp->len; i++) }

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
