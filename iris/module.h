#ifndef H_IRIS_MODULE
#define H_IRIS_MODULE

#include "iris/iris.h"
#include "iris/lexer.h"
#include "iris/parser.h"

#define IRIS_MODULE_PATH_BUFF_SIZE 4096
#define IRIS_MODULE_DEF_EXPRTS_CAP 2
#define IRIS_MODULE_DEF_DEPS_CAP   2

size_t      Iris_ModuleLoad(Iris* iris, const Iris_String* path);
Iris_String Iris_ModuleNewPath(const Iris_String* path);
size_t      Iris_ModuleIsLoaded(const Iris* iris, const Iris_String* path);

#endif
