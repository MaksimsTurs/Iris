#ifndef H_IRIS_MODULE
#define H_IRIS_MODULE

#include "iris/iris.h"
#include "iris/lexer.h"
#include "iris/parser.h"
#include "iris/mem.h"
#include "iris/typedef.h"
#include "iris/utils.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>

#define IRIS_MODULE_PATH_BUFF_SIZE PATH_MAX
#define IRIS_MODULE_INVALID_ID     UINT16_MAX
#define IRIS_MODULE_DEF_EXPRTS_CAP 2
#define IRIS_MODULE_DEF_DEPS_CAP   2

size_t Iris_ModuleLoad(Iris* iris, Iris_ImprtKind kind, const Iris_String* path);

#endif
