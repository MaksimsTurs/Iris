#include "iris/iris.h"
#include "iris/module.h"

static Iris_String Iris_ModuleExtractNameFromPath(const Iris_String* path)
{
  size_t i = 0;
  Iris_String name = {0};

  for(i = path->len; i >= 0 && path->buff[i] != '/'; i--);
  name = Iris_StringNew(path->buff + i + 1);
  Iris_StringChopN(name, 5);
  
  return name;
}

static void_t Iris_ModuleNew(Iris* iris, const Iris_String* path, Iris_Module* module)
{
  module->name = Iris_ModuleExtractNameFromPath(path);
  module->src = Iris_LoadSource(iris->mem, path);
  module->id = iris->modules.len;
  
  Iris_ArrayNew(module->deps, IRIS_MODULE_DEF_DEPS_CAP);
  if(!module->deps.buff)
    Iris_Panic("failed to allocate memory for dependencies list buffer");
  
  Iris_ArrayNew(module->exprts, IRIS_MODULE_DEF_EXPRTS_CAP);
  if(!module->exprts.buff)
    Iris_Panic("failed to allocate memory for export table buffer");
}

size_t Iris_ModuleLoad(Iris* iris, const Iris_String* path)
{
  Iris_Module module = {0};
  Iris_String full_path = Iris_ModuleNewPath(path);

  Iris_ModuleNew(iris, &full_path, &module);
  Iris_LexerNew(&module);
  Iris_LexerTokenize(&module);
    
  if(Iris_HasFlag(iris->opt.flags, FLAG_PTOKENS)) Iris_LexerDump(&module);

  Iris_ParserNew(&module);
  Iris_ParserParse(iris, &module);
    
  if(Iris_HasFlag(iris->opt.flags, FLAG_PAST)) Iris_ParserDump(module.parser.root);

  if(!Iris_ArrayHasCap(iris->modules)) Iris_ArrayRealloc(iris->modules, iris->modules.cap * 2);
  if(!iris->modules.buff) Iris_Panic("failed to expand modules array");
  Iris_ArrayPush(iris->modules, module);

  return module.id;
}

Iris_String Iris_ModuleNewPath(const Iris_String* path)
{
  Iris_String full_path = {0};
  static char_t buff[IRIS_MODULE_PATH_BUFF_SIZE] = {0};

  if(!getcwd(buff, IRIS_MODULE_PATH_BUFF_SIZE))
    Iris_Panic("failed get current working directory");

  full_path = Iris_StringNew(buff);
  Iris_StringAppend(&full_path, "/");
  Iris_StringAppend(&full_path, path->buff);
  
  if(!Iris_IsValidFile(path->buff, path->len))
  {
    Iris_StringAppend(&full_path, ".");
    Iris_StringAppend(&full_path, IRIS_EXTENSION);
  }
  
  return full_path;
}

size_t Iris_ModuleIsLoaded(const Iris* iris, const Iris_String* path)
{
  Iris_Module module = {0};

  for(size_t i = 0; i < iris->modules.len; i++)
  {
    module = iris->modules.buff[i];
    if(Iris_StrnCmp(module.src.path.buff, path->buff, Iris_Max(module.src.path.len, path->len))) return i;
  }

  return IRIS_MODULE_INVALID_ID;
}
