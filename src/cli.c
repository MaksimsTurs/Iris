#include "iris/cli.h"

#define IRIS_VERSION "0.3.0-alpha"

// TODO: Add proper Window support.
// TODO: Add proper MacOS support.

static const char_t* g_target_names[] = { "Linux-x86_64", "Windows-x86_64", null };

#define Iris_PrintText(text)         printf("  %s\n", text);
#define Iris_PrintSection(head)      printf(IRIS_ANSI_DIM head IRIS_ANSI_RES ":\n")
#define Iris_PrintOption(name, desc) do { \
  printf("  %-10s-- ", name);             \
  printf("%s\n", desc);                   \
} while(false)
#define Iris_PrintVersion()   printf(IRIS_ANSI_DIM "Iris version: " IRIS_ANSI_RES IRIS_VERSION"\n")
#define Iris_PrintUsage() do {                                          \
  Iris_PrintSection("Usage");                                           \
  Iris_PrintText("irisc");                                              \
  Iris_PrintText("irisc <help | version>");                             \
  Iris_PrintText("irisc <inputfile> [...<option> [value]]");            \
  Iris_PrintSection("Printing Options");                                \
  Iris_PrintOption("usage",     "Print this usage text.");              \
  Iris_PrintOption("version",   "Print version of the compiler.");      \
  Iris_PrintOption("targets",   "Print supported architectures.");      \
  Iris_PrintOption("tokens",    "Print generated tokens.");             \
  Iris_PrintOption("ast",       "Print generated ast.");                \
  Iris_PrintSection("Build Options");                                   \
  Iris_PrintOption("out",       "Set name of the program.");            \
} while(false)
#define Iris_PrintTargets() for(size_t $i = 0; g_target_names[$i]; $i++) Iris_PrintText(g_target_names[$i])

void_t Iris_Cli(Iris* iris, char_t** args, i32_t len)
{
  size_t arg_len = 0;

  if(len == 1)
  {
    Iris_PrintUsage();
    Iris_Terminate();
  }

  for(i32_t i = 1; i < len; i++)
  {
    arg_len = strlen(args[i]);
    
    if(Iris_IsSomeWord(args[i], arg_len, "help"))
    {
      Iris_PrintUsage();
      Iris_Terminate();
    }
    else if(Iris_IsSomeWord(args[i], arg_len, "version"))
    {
      Iris_PrintVersion();
      Iris_Terminate();
    }
    else if(Iris_IsSomeWord(args[i], arg_len, "targets"))
    {
      Iris_PrintTargets();
      Iris_Terminate();
    }
    else if(Iris_IsSomeWord(args[i], arg_len, "tokens"))
      Iris_SetFlag(iris->opt.flags, FLAG_PTOKENS);
    else if(Iris_IsSomeWord(args[i], arg_len, "ast"))
      Iris_SetFlag(iris->opt.flags, FLAG_PAST);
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
  
  if(!iris->opt.out.len) iris->opt.out = Iris_StringNew("out");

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
}
