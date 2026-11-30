#ifndef H_IRIS_MODULE
#define H_IRIS_MODULE

#include "iris/typedef.h"

typedef struct
{
  i64_t* buff;
  i64_t  cap;
  i64_t  len;
} Iris_ModuleImprts;

typedef struct
{
  const char_t*     path;
  i64_t             id;
  Iris_ModuleImprts imprts;
} Iris_Module;

typedef struct
{
  Iris_Module* buff;
  i64_t        cap;
  i64_t        len;
} Iris_Modules;

#endif
