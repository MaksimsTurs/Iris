#ifndef H_IRIS_SEMANTIC
#define H_IRIS_SEMANTIC

#include "iris/iris.h"
#include "iris/parser.h"

void_t    Iris_SemaAnalyse(Iris* iris);
Iris_Type Iris_SemaGetType(const Iris_Node* node);

#endif
