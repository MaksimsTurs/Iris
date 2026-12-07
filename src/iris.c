#include "iris/iris.h"
#include "iris/lexer.h"
#include "iris/parser.h"
#include "iris/semantic.h"
#include "iris/codegen.h"

#define IRIS_VERSION "0.2.0-alpha"

static const char_t* g_target_names[] = { "Linux-x86_64", null };

#define Iris_PrintText(text)         printf("  %s\n", text);
#define Iris_PrintSection(head)      printf(IRIS_ANSI_DIM head IRIS_ANSI_RES ":\n")
#define Iris_PrintOption(name, desc) do { \
  printf("  %-10s-- ", name);             \
  printf("%s\n", desc);                   \
} while(0)
#define Iris_PrintVersion()   printf(IRIS_ANSI_DIM "Iris version: " IRIS_ANSI_RES IRIS_VERSION"\n")
#define Iris_PrintMainUsage() do {                                          \
  Iris_PrintSection("Usage");                                               \
  Iris_PrintText("irisc");                                                  \
  Iris_PrintText("irisc <help | version>");                                 \
  Iris_PrintText("irisc <inputfile> [...<option> <value>]");                \
  Iris_PrintSection("Printing Options");                                    \
  Iris_PrintOption("usage",     "Print this usage text.");                  \
  Iris_PrintOption("version",   "Print version of the compiler.");          \
  Iris_PrintOption("targets",   "Print supported architectures.");          \
  Iris_PrintOption("tokens",    "Print generated tokens.");                 \
  Iris_PrintOption("ast",       "Print generated ast.");                    \
  Iris_PrintOption("code",      "Print generated code.");                   \
  Iris_PrintSection("Build Options");                                       \
  Iris_PrintOption("out",       "Set name of the programm.");               \
} while(0)
#define Iris_PrintTargets() for(size_t $i = 0; g_target_names[$i]; $i++) Iris_PrintText(g_target_names[$i])

static bool_t Iris_CollectOpts(Iris* iris, char_t** args, i32_t len)
{
  size_t arg_len = 0;

  if(len == 1)
  {
    Iris_PrintMainUsage();
    return false;
  }

  for(i32_t i = 1; i < len; i++)
  {
    arg_len = Iris_As(size_t, strlen(args[i]));
    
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
    else if(Iris_IsSomeWord(args[i], arg_len, "targets"))
    {
      Iris_PrintTargets();
      return false;
    }
    else if(Iris_IsSomeWord(args[i], arg_len, "tokens"))
      Iris_SetFlag(iris->opt.flags, FLAG_PTOKENS);
    else if(Iris_IsSomeWord(args[i], arg_len, "ast"))
      Iris_SetFlag(iris->opt.flags, FLAG_PAST);
    else if(Iris_IsSomeWord(args[i], arg_len, "code"))
      Iris_SetFlag(iris->opt.flags, FLAG_PCODE);
    else if(Iris_IsSomeWord(args[i], arg_len, "out"))
    {
      i++;
      if(i + 1 > len) Iris_Panic("\"out\" option was passed, but value not");
      iris->opt.out = Iris_StringNew(args[i]);
    }
    else if(Iris_IsValidFile(args[i], arg_len))
    {
      iris->opt.inp = Iris_StringNew(args[i]);
    }
    else
      Iris_Panic("unknown option \"%s\"", args[i]);
  }

  if(!iris->opt.inp.buff) Iris_Panic("input file was not provided");

  return true;
}

static void_t Iris_New(Iris* iris)
{
  iris->mem = Iris_ArenaNew(IRIS_DEF_ARENA_SIZE);
  if(!iris->mem) Iris_Panic("could not allocate memory for compiler");
  
  Iris_ArrayNew(iris->modules, IRIS_DEF_MODULES_CAP);
  if(!iris->modules.buff) Iris_Panic("could not allocate memory for modules buffer");
  
  Iris_ArrayNew(iris->libs, IRIS_DEF_MODULES_CAP);
  if(!iris->libs.buff) Iris_Panic("could not allocate memory for compiler");
  
  Iris_SetFlag(iris->opt.flags, TARGET_LINUX_X86_64);

  iris->cmd_qbe = Iris_StringNew("bin/qbe ");
  Iris_StringAppendWithLen(&iris->cmd_qbe, iris->opt.out.buff, iris->opt.out.len);
  Iris_StringAppend(&iris->cmd_qbe, ".ssa ");
  Iris_StringAppend(&iris->cmd_qbe, "-o ");
  Iris_StringAppendWithLen(&iris->cmd_qbe, iris->opt.out.buff, iris->opt.out.len);
  Iris_StringAppend(&iris->cmd_qbe, ".s");

  iris->cmd_as = Iris_StringNew("as ");
  Iris_StringAppend(&iris->cmd_as, "-o ");
  Iris_StringAppendWithLen(&iris->cmd_as, iris->opt.out.buff, iris->opt.out.len);
  Iris_StringAppend(&iris->cmd_as, ".o ");
  Iris_StringAppendWithLen(&iris->cmd_as, iris->opt.out.buff, iris->opt.out.len);
  Iris_StringAppend(&iris->cmd_as, ".s");

  iris->cmd_linker = Iris_StringNew("ld ");
  Iris_StringAppend(&iris->cmd_linker, "-o ");
  Iris_StringAppendWithLen(&iris->cmd_linker, iris->opt.out.buff, iris->opt.out.len);
  Iris_StringAppend(&iris->cmd_linker, " ");
  Iris_StringAppendWithLen(&iris->cmd_linker, iris->opt.out.buff, iris->opt.out.len);
  Iris_StringAppend(&iris->cmd_linker, ".o");
}

i32_t Iris_Compile(char_t** args, i32_t len)
{
  Iris iris = {0};
  Iris_Codegen codegen = {0};

  if(!Iris_CollectOpts(&iris, args, len)) return 0;
  if(!iris.opt.out.len) iris.opt.out = Iris_StringNew("out");

  Iris_New(&iris);
  Iris_ModuleLoad(&iris, IMPRT_MOD, &iris.opt.inp);
  
  if(Iris_HasFlag(iris.opt.flags, FLAG_PTOKENS))
  {
    for(size_t i = 0; i < iris.modules.len; i++)
      Iris_LexerDump(&iris.modules.buff[i]);
  }

  if(Iris_HasFlag(iris.opt.flags, FLAG_PAST))
  {
    for(size_t i = 0; i < iris.modules.len; i++)
      Iris_ParserDump(iris.modules.buff[i].parser.root);
  }

  Iris_SemanticAnalyse(&iris);

  Iris_CodegenNew(&codegen);
  Iris_CodegenGenerate(&iris, &codegen);

  for(size_t i = 0; i < iris.libs.len; i++)
  {
    Iris_StringAppend(&iris.cmd_linker, " -");
    Iris_StringAppendWithLen(&iris.cmd_linker, iris.libs.buff[i].path.buff, iris.libs.buff[i].path.len);
    if(i + 1 > iris.libs.len) Iris_StringAppend(&iris.cmd_linker, " ");
  }

  Iris_StringAppend(&iris.cmd_linker, " --dynamic-linker /usr/lib/ld-linux-x86-64.so.2");
  system(Iris_StringToCString(&iris.cmd_as));
  system(Iris_StringToCString(&iris.cmd_linker));

  return 0;
}
