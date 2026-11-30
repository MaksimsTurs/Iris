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
#define IRIS_WARN            IRIS_ANSI_YELLOW "Warning"
#define IRIS_WARN_UNKNOWN_TK "UnknownToken"
#define IRIS_ERR             IRIS_ANSI_RED "Error"
#define IRIS_ERR_TYPE        "Type"
#define IRIS_ERR_SYNTAX      "Syntax"
#define IRIS_ERR_NOT_FOUND   "NotFound"
#define IRIS_ERR_REDEFINED   "Redefined"
#define IRIS_EXTENSION       "iris"

#define Iris_Attr(...)                  __attribute__((__VA_ARGS__))
#define Iris_Panic(...)                 do { printf(IRIS_ERR IRIS_ANSI_RES " [%s:%i]: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n!"); exit(-1); } while(false)
#define Iris_As($T, $val)               (($T)($val))
#define Iris_Max($a, $b)                ($a) > ($b) ? ($a) : ($b)
#define Iris_IsSomeToken($token, $word) Iris_StrnCmp(($token)->ptr, $word, Iris_Max(($token)->len, (i64_t)(sizeof($word) - 1)))
#define Iris_Diagnostic($type, $sufix, $loc, ...) do {                            \
  printf($type "[" $sufix "]" IRIS_ANSI_RES);                                     \
  printf("[%s:%li:%li]: ", ($loc)->path, ($loc)->row, ($loc)->col); \
  printf(__VA_ARGS__);                                                            \
  printf("!\n");                                                                  \
  exit(-1);                                                                       \
} while(false)

typedef struct
{
  char_t* path;
  char_t* buff;
  u64_t   cap;
  u64_t   len;
  u64_t   iter;
} Iris_Source;

typedef struct
{
  char_t* path;
  i64_t   row;
  i64_t   col;
} Iris_Location;

Iris_Source Iris_LoadSource(const char_t* modulepath);
void_t      Iris_DumpSource(const char_t* code, i64_t len);
bool_t      Iris_IsSource(const char_t* modulepath);
bool_t      Iris_StrnCmp(const char_t* sa, const char_t* sb, i64_t len);

#endif

