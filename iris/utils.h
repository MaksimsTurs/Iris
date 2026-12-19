#ifndef H_IRIS_UTILS
#define H_IRIS_UTILS

#include "iris/mem.h"
#include "iris/typedef.h"

#include <stdio.h>
#include <string.h>

#define IRIS_ANSI_RES        "\033[0m"
#define IRIS_ANSI_DIM        "\033[2m"
#define IRIS_ANSI_RED        "\033[91;1m"
#define IRIS_ANSI_YELLOW     "\033[93;1m"
#define IRIS_ERR             IRIS_ANSI_RED "Error"
#define IRIS_ERR_LEXER       "Lexing"
#define IRIS_ERR_IMPRT       "Import"
#define IRIS_ERR_TYPE        "Type"
#define IRIS_ERR_SYNTAX      "Syntax"
#define IRIS_ERR_NOT_FOUND   "NotFound"
#define IRIS_ERR_REDEFINED   "Redefined"
#define IRIS_EXTENSION       "iris"

#define Iris_Attr(...)                   __attribute__((__VA_ARGS__))
#define Iris_Unused(x)                   ((void)(x))
#define Iris_As(T, val)                  ((T)(val))
#define Iris_Max(a, b)                   ((a) > (b) ? (a) : (b))
#define Iris_IsSomeToken(token, word)    !!Iris_StrnCmp(token->ptr, word, Iris_Max(token->len, sizeof(word) - 1))
#define Iris_IsSomeWord(buff, len, word) !!Iris_StrnCmp(buff, word, Iris_Max(len, sizeof(word) - 1))
#define Iris_HasPrefix(buff, prefix)     !!Iris_StrnCmp(buff, prefix, sizeof(prefix) - 1)
#define Iris_Terminate()                 exit(-1)
#define Iris_Panic(...)                  do {                     \
  printf(IRIS_ERR IRIS_ANSI_RES "[%s:%i]: ", __FILE__, __LINE__); \
  printf(__VA_ARGS__);                                            \
  printf("!\n");                                                  \
  exit(-1);                                                       \
} while(false)
#define Iris_Diagnostic(type, sufix, loc, ...) do {                   \
  printf(type "[" sufix "]" IRIS_ANSI_RES);                           \
  printf("[%s:%li:%li]: ", (loc)->path.buff, (loc)->row, (loc)->col); \
  printf(__VA_ARGS__);                                                \
  printf("!\n");                                                      \
  exit(-1);                                                           \
} while(false)

#define Iris_StringChopN(str, n) do { \
  if(n > str.len) str.len = 0;        \
  else str.len -= n;                  \
  str.buff[str.len] = '\0';           \
} while(false)

typedef struct
{
  char_t* buff;
  size_t  cap;
  size_t  len;
} Iris_String;

typedef struct
{
  Iris_String path;
  char_t*     buff;
  size_t      cap;
  size_t      len;
  size_t      iter;
} Iris_Source;

typedef struct
{
  Iris_String path;
  size_t      row;
  size_t      col;
} Iris_Location;

Iris_Source   Iris_LoadSource(Iris_Arena* arena, const Iris_String* path);
void_t        Iris_DumpSource(const Iris_Source* src);
bool_t        Iris_IsValidFile(const char_t* path, size_t len);
bool_t        Iris_StrnCmp(const char_t* sa, const char_t* sb, size_t len);
Iris_String   Iris_StringNew(const char_t* str);
void_t        Iris_StringAppend(Iris_String* str, const char_t* val);

#endif

