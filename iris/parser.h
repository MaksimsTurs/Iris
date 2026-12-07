#ifndef H_IRIS_PARSER
#define H_IRIS_PARSER

#include "iris/module.h"

#define IRIS_PARSER_DIAGNOSTIC_MSG_BUF_SIZE 2024
#define IRIS_PARSER_DEF_ARR_CAP             8

void_t        Iris_ParserNew(Iris_Module* module);
void_t        Iris_ParserParse(Iris* iris, Iris_Module* module);
void_t        Iris_ParserDestroy(Iris_Module* module);
void_t        Iris_ParserDump(const Iris_Node* node);
void_t        Iris_ParserResolve(Iris_Module* module);
size_t        Iris_ParserTypeKindToSize(Iris_TypeKind kind);
const char_t* Iris_ParserOpKindToString(Iris_OpKind kind);
const char_t* Iris_ParserTypeToString(const Iris_Type* type);

#endif
