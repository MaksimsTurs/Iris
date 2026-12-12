#include "iris/iris.h"
#include "iris/lexer.h"
#include "iris/parser.h"
#include "iris/semantic.h"
#include "iris/codegen.h"

#define IRIS_VERSION "0.2.0-alpha"

// TODO: Add proper Window support.
// TODO: Add proper MacOS support.

static const char_t* g_target_names[] = { "Linux-x86_64", "Windows-x86_64", null };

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
  Iris_PrintText("irisc <inputfile> [...<option> [value]]");                \
  Iris_PrintSection("Printing Options");                                    \
  Iris_PrintOption("usage",     "Print this usage text.");                  \
  Iris_PrintOption("version",   "Print version of the compiler.");          \
  Iris_PrintOption("targets",   "Print supported architectures.");          \
  Iris_PrintOption("tokens",    "Print generated tokens.");                 \
  Iris_PrintOption("ast",       "Print generated ast.");                    \
  Iris_PrintSection("Build Options");                                       \
  Iris_PrintOption("out",       "Set name of the program.");                \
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
      if(i + 1 >= len) Iris_Panic("option \"out\" takes on a value");
      iris->opt.out = Iris_StringNew(args[i]);
    }
    else if(Iris_IsValidFile(args[i], arg_len))
    {
      if(iris->opt.inp.len) Iris_Panic("input file was already provided");
      iris->opt.inp = Iris_StringNew(args[i]);
    }
    else
      Iris_Panic("unknown option \"%s\"", args[i]);
  }

  if(!iris->opt.inp.len) Iris_Panic("input file was not provided");

  if(!Iris_HasTarget(iris->opt.flags))
  {
    #if defined(_WIN32)
      Iris_SetFlag(iris->opt.flags, TARGET_WIN_X86_64);
    #elif defined(__linux__)
      Iris_SetFlag(iris->opt.flags, TARGET_LINUX_X86_64);
    #elif defined(__APPLE__) && defined(__MACH__)
      #error MacOS is not supported yet.
    #else
      #error Can not auto select target, unsuported os.
    #endif
  }

  return true;
}

static void_t Iris_New(Iris* iris)
{
  iris->mem = Iris_ArenaNew(IRIS_DEF_ARENA_SIZE);
  if(!iris->mem) Iris_Panic("failed to allocate memory for compiler");
  
  Iris_ArrayNew(iris->modules, IRIS_DEF_ARRAY_CAP);
  if(!iris->modules.buff) Iris_Panic("failed to allocate memory for modules array");
  
  Iris_ArrayNew(iris->libs, IRIS_DEF_ARRAY_CAP);
  if(!iris->libs.buff) Iris_Panic("failed to allocate memory for native libraries array");
}

static Iris_String Iris_NewLinkerCmd(const Iris* iris)
{
  Iris_String cmd = {0};

  if(Iris_HasFlag(iris->opt.flags, TARGET_LINUX_X86_64))
  {
    Iris_StringAppend(&cmd, "ld");
    Iris_StringAppend(&cmd, " ");
    Iris_StringAppend(&cmd, "-o");
    Iris_StringAppend(&cmd, " ");
    Iris_StringAppend(&cmd, iris->opt.out.buff);
    Iris_StringAppend(&cmd, " ");
    Iris_StringAppend(&cmd, iris->opt.out.buff);
    Iris_StringAppend(&cmd, ".o");
    Iris_StringAppend(&cmd, " ");
    Iris_StringAppend(&cmd, "/lib64/crt1.o");
    Iris_StringAppend(&cmd, " ");
    Iris_StringAppend(&cmd, "/lib64/crti.o");
    Iris_StringAppend(&cmd, " ");
    
    for(size_t i = 0; i < iris->libs.len; i++)
    {
      if(iris->libs.buff[i].is_sys) Iris_StringAppend(&cmd, "-");
      Iris_StringAppend(&cmd, iris->libs.buff[i].path.buff);
      Iris_StringAppend(&cmd, " ");
    }
    
    Iris_StringAppend(&cmd, "-lc");
    Iris_StringAppend(&cmd, " ");
    Iris_StringAppend(&cmd, "/lib64/crtn.o");
    Iris_StringAppend(&cmd, " ");
    Iris_StringAppend(&cmd, "--dynamic-linker /lib64/ld-linux-x86-64.so.2");
  }

  return cmd;
}

static Iris_String Iris_NewAsmCmd(const Iris_Opts* opt)
{
  Iris_String cmd = {0};

  if(Iris_HasFlag(opt->flags, TARGET_LINUX_X86_64))
  {
    Iris_StringAppend(&cmd, "as");
    Iris_StringAppend(&cmd, " ");
    Iris_StringAppend(&cmd, "-o");
    Iris_StringAppend(&cmd, " ");
    Iris_StringAppend(&cmd, opt->out.buff);
    Iris_StringAppend(&cmd, ".o");
    Iris_StringAppend(&cmd, " ");
    Iris_StringAppend(&cmd, opt->out.buff);
    Iris_StringAppend(&cmd, ".s");
  }

  return cmd;
}

static Iris_String Iris_NewQbeCmd(const Iris_Opts* opt)
{
  Iris_String cmd = {0};

  Iris_StringAppend(&cmd, "bin/qbe");
  Iris_StringAppend(&cmd, " ");
  Iris_StringAppend(&cmd, opt->out.buff);
  Iris_StringAppend(&cmd, ".ssa");
  Iris_StringAppend(&cmd, " ");
  Iris_StringAppend(&cmd, "-o");
  Iris_StringAppend(&cmd, " ");
  Iris_StringAppend(&cmd, opt->out.buff);
  Iris_StringAppend(&cmd, ".s");
  Iris_StringAppend(&cmd, " ");
  Iris_StringAppend(&cmd, "-t");
  Iris_StringAppend(&cmd, " ");

  if(Iris_HasFlag(opt->flags, TARGET_LINUX_X86_64))
    Iris_StringAppend(&cmd, "amd64_sysv");
  else
    Iris_StringAppend(&cmd, "amd64_win");
  
  return cmd;
}

i32_t Iris_Compile(char_t** args, i32_t len)
{
  Iris iris = {0};
  Iris_String cmd = {0};

  if(!Iris_CollectOpts(&iris, args, len)) return 0;
  if(!iris.opt.out.len) iris.opt.out = Iris_StringNew("out");
 
  Iris_New(&iris);
  Iris_ModuleLoad(&iris, &iris.opt.inp);
  
  if(Iris_HasFlag(iris.opt.flags, FLAG_PTOKENS))
    for(size_t i = 0; i < iris.modules.len; i++) Iris_LexerDump(&iris.modules.buff[i]);

  if(Iris_HasFlag(iris.opt.flags, FLAG_PAST))
    for(size_t i = 0; i < iris.modules.len; i++) Iris_ParserDump(iris.modules.buff[i].parser.root);

  Iris_SemanticAnalyse(&iris);
  Iris_CodegenGenerate(&iris);

  cmd = Iris_NewQbeCmd(&iris.opt);
  if(system(cmd.buff) == -1) return 1;
  cmd = Iris_NewAsmCmd(&iris.opt);
  if(system(cmd.buff) == -1) return 1;
  cmd = Iris_NewLinkerCmd(&iris);
  if(system(cmd.buff) == -1) return 1;

  return 0;
}
