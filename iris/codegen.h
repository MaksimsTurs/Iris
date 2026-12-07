#ifndef H_IRIS_BYTECODE
#define H_IRIS_BYTECODE

#include "iris/iris.h"
#include "iris/semantic.h"

typedef struct 
{
  FILE*  out;
} Iris_Codegen;

void_t Iris_CodegenNew(Iris_Codegen* codegen);
void_t Iris_CodegenGenerate(Iris* iris, Iris_Codegen* codegen);

#endif
