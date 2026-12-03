#ifndef H_IRIS_PARSER
#define H_IRIS_PARSER

#include "iris/module.h"
#include "iris/utils.h"
#include "iris/mem.h"
#include "iris/typedef.h"

#include <float.h>

#define IRIS_PARSER_DEF_ARR_CAP 8

void_t        Iris_ParserNew(Iris_Module* module);
void_t        Iris_ParserParse(Iris* iris, Iris_Module* module);
void_t        Iris_ParserDestroy(Iris_Module* module);
void_t        Iris_ParserResolve(Iris* iris);
void_t        Iris_ParserDump(const Iris_Node* node);
size_t         Iris_ParserGetSizeOfFromTypeKind(Iris_TypeKind kind);
const char_t* Iris_ParserNodeKindToString(Iris_NodeKind kind);
const char_t* Iris_ParserOpKindToString(Iris_OpKind kind);
const char_t* Iris_ParserTypeKindToString(Iris_TypeKind kind);
const char_t* Iris_ParserImrptKindToString(Iris_ImprtKind kind);

#endif
