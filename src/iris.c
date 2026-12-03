#include "iris/iris.h"
#include "iris/lexer.h"
#include "iris/parser.h"
#include "iris/typedef.h"

#define IRIS_VERSION "0.0.0-alpha"

#define Iris_PrintVersion()   printf(IRIS_ANSI_DIM "Iris version: " IRIS_ANSI_RES IRIS_VERSION"\n")
#define Iris_PrintMainUsage() do {                                          \
  Iris_PrintSection("Usage");                                               \
  Iris_PrintText("irisc");                                                  \
  Iris_PrintText("irisc <help | version>");                                 \
  Iris_PrintText("irisc <filepath> [...<option> <value>]");                 \
  Iris_PrintSection("Base Options");                                        \
  Iris_PrintOption("usage",     "Prints this usage text.");                 \
  Iris_PrintOption("version",   "Prints version of a interpreter.");        \
  Iris_PrintSection("Printing Options");                                    \
  Iris_PrintOption("ptokens",   "Prints generated tokens.");                \
  Iris_PrintOption("past",      "Prints generated abstract syntax tree.");  \
  Iris_PrintOption("pcode",     "Prints generated code.");                  \
} while(0)
#define Iris_PrintText(text)         printf("  " text "\n");
#define Iris_PrintSection(head)      printf(IRIS_ANSI_DIM head IRIS_ANSI_RES ":\n")
#define Iris_PrintOption(name, desc) do { \
  printf("  %-10s-- ", name);             \
  printf("%s\n", desc);                   \
} while(0)

static bool_t Iris_CollectOpts(Iris* iris, char_t** args, i32_t len)
{
  u64_t arg_len = 0;

  if(len == 1)
  {
    Iris_PrintMainUsage();
    return false;
  }

  for(i32_t i = 1; i < len; i++)
  {
    arg_len = strlen(args[i]);
    
    if(Iris_IsSomeWord(args[i], arg_len, "help"))
    {
      Iris_PrintMainUsage();
      return false;
    }
    else if(Iris_IsSomeWord(args[i], arg_len, "version"))
    {
      Iris_PrintVersion();
      return false;
    }
    else if(Iris_IsSomeWord(args[i], arg_len, "ptokens"))
      Iris_SetFlag(iris->opt.flags, FLAG_PTOKENS);
    else if(Iris_IsSomeWord(args[i], arg_len, "past"))
      Iris_SetFlag(iris->opt.flags, FLAG_PAST);
    else if(Iris_IsSomeWord(args[i], arg_len, "pcode"))
      Iris_SetFlag(iris->opt.flags, FLAG_PCODE);
    else if(Iris_IsValidFile(args[i], arg_len))
    {
      iris->opt.path.buff = args[i];
      iris->opt.path.len = arg_len;
      iris->opt.path.cap = arg_len;
    }
    else
      Iris_Panic("unknown argument \"%s\"", args[i]);
  }

  if(!iris->opt.path.buff) Iris_Panic("input file was not provided");

  return true;
}

static void_t Iris_New(Iris* iris)
{
  iris->mem = Iris_ArenaNew(IRIS_DEF_ARENA_SIZE);
  if(!iris->mem) Iris_Panic("could not allocate memory for compiler");
  Iris_ArrayNew(iris->modules, IRIS_DEF_MODULES_CAP);
  if(!iris->modules.buff) Iris_Panic("could not allocate memory for modules buffer");
}

i32_t Iris_Compile(char_t** args, i32_t len)
{
  Iris iris = {0};

  if(!Iris_CollectOpts(&iris, args, len)) return 0;
  
  Iris_New(&iris);
  Iris_ModuleLoad(&iris, IMPRT_MOD, &iris.opt.path);
  Iris_ParserResolve(&iris);
  
  if(Iris_HasFlag(iris.opt.flags, FLAG_PTOKENS))
  {
    for(i64_t i = 0; i < iris.modules.len; i++)
      Iris_LexerDump(&iris.modules.buff[i]);
  }

  if(Iris_HasFlag(iris.opt.flags, FLAG_PAST))
  {
    for(i64_t i = 0; i < iris.modules.len; i++)
      Iris_ParserDump(iris.modules.buff[i].parser.root);
  }
  
  return 0;
}
