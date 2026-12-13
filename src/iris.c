#include "iris/iris.h"
#include "iris/sema.h"
#include "iris/codegen.h"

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

void_t Iris_Compile(Iris* iris)
{
  Iris_String cmd = {0};

  Iris_New(iris); 
  Iris_ModuleLoad(iris, &iris->opt.inp);
  Iris_SemaAnalyse(iris);
  Iris_CodegenGenerate(iris);
  
  if(Iris_HasFlag(iris->opt.flags, FLAG_PTOKENS))
    for(size_t i = 0; i < iris->modules.len; i++) Iris_LexerDump(&iris->modules.buff[i]);

  if(Iris_HasFlag(iris->opt.flags, FLAG_PAST))
    for(size_t i = 0; i < iris->modules.len; i++) Iris_ParserDump(iris->modules.buff[i].parser.root);

  cmd = Iris_NewQbeCmd(&iris->opt);
  if(system(cmd.buff) == -1) Iris_Panic("failed to generate asembly");
  cmd = Iris_NewAsmCmd(&iris->opt);
  if(system(cmd.buff) == -1) Iris_Panic("failed to asemble the program");
  cmd = Iris_NewLinkerCmd(iris);
  if(system(cmd.buff) == -1) Iris_Panic("failed to link the program");
}
