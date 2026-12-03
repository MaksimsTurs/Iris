#include "iris/mem.h"
#include "iris/utils.h"

#define Iris_ArenaHasMemory($arena, $needed) ((($arena)->used + ($needed)) <= ($arena)->allocated)

static Iris_Arena* Iris_ArenaFindFree(Iris_Arena* arena, i64_t size)
{
  while(arena)
  {
    if(Iris_ArenaHasMemory(arena, size)) break;
    else if(arena->next != null)         arena = arena->next;
    else                                 arena = null;
  }

  return arena;
}

Iris_Arena* Iris_ArenaNew(i64_t size)
{
  Iris_Arena* arena = Iris_As(Iris_Arena*, malloc(sizeof(Iris_Arena) + size));
  if(!arena) return null;
  arena->buff = Iris_As(ptr_t, arena + 1);
  arena->allocated = size;
  arena->used = 0;
  arena->next = null;
  arena->tail = arena;

  return arena;
}

ptr_t Iris_ArenaAlloc(Iris_Arena* arena, i64_t size)
{
  Iris_Arena* tmp = arena;
  ptr_t addr = null;

  if(!Iris_ArenaHasMemory(tmp, size)) tmp = Iris_ArenaFindFree(tmp, size);
  
  if(!tmp)
  {
    tmp = Iris_ArenaNew(arena->allocated);
    if(!tmp) return null;
    arena->tail->next = tmp;
    arena->tail = tmp;
  }

  if(tmp->allocated < size) return null;
  addr = Iris_As(ptr_t, tmp->buff + tmp->used);
  tmp->used += size;

  return addr;
}

void_t Iris_ArenaFree(Iris_Arena* arena)
{
  Iris_Arena* tmp = null;

  while(arena)
  {
    if(arena->next)
    {
      arena->used = 0;
      arena->allocated = 0;
      arena->buff = null;
      arena->tail = null;
      tmp = arena->next;
      arena->next = null;
      free(arena);
      arena = tmp;
    }
    else
    {
      arena = null;
    }
  }
}
