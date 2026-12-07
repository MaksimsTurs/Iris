#ifndef H_IRIS_SEMANTIC
#define H_IRIS_SEMANTIC

#include "iris/iris.h"

void_t Iris_SemanticAnalyse(Iris* iris);
bool_t Iris_SemanticIsInteger(Iris_TypeKind kind);
bool_t Iris_SemanticIsFloat(Iris_TypeKind kind);

#endif
