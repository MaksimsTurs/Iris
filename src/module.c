#include "iris/module.h"
#include "iris/lexer.h"
#include "iris/parser.h"

static size_t Iris_ModuleIsLoaded(const Iris* iris, const Iris_String* path)
{
  Iris_Module module = {0};

  for(size_t i = 0; i < iris->modules.len; i++)
  {
    module = iris->modules.buff[i];
    if(Iris_StrnCmp(module.src.path.buff, path->buff, Iris_Max(module.src.path.len, path->len))) return i;
  }

  return IRIS_MODULE_INVALID_ID;
}

static Iris_String Iris_ModuleNewPath(const Iris_String* path, bool_t is_native)
{
  Iris_String full_path = {0};
  bool_t should_append_extension = !Iris_IsValidFile(path->buff, path->len);
  static char_t buff[IRIS_MODULE_PATH_BUFF_SIZE] = {0};

  // TODO: Maybe write custom getcwd that returns the size of cwd, so we don't need to do extra strlen call.
  if(!getcwd(buff, IRIS_MODULE_PATH_BUFF_SIZE)) Iris_Panic("could not get current working directory");

  full_path = Iris_StringNew(buff);
  Iris_StringAppend(&full_path, "/");
  Iris_StringAppendWithLen(&full_path, path->buff, path->len);
  
  if(should_append_extension)
  {
    Iris_StringAppend(&full_path, ".");
    if(is_native) Iris_StringAppend(&full_path, IRIS_DLL_EXTENSION);
    else Iris_StringAppend(&full_path, IRIS_EXTENSION);
  }
  
  return full_path;
}

void_t Iris_ModuleNew(Iris* iris, const Iris_String* path, Iris_Module* module)
{
  module->src = Iris_LoadSource(iris->mem, path);
  module->id = iris->modules.len;
  Iris_ArrayNew(module->deps, IRIS_MODULE_DEF_DEPS_CAP);
  if(!module->deps.buff) Iris_Panic("could not allocate dependencies list buffer");
  Iris_ArrayNew(module->exprts, IRIS_MODULE_DEF_EXPRTS_CAP);
  if(!module->exprts.buff) Iris_Panic("could not allocate export table buffer");
}

size_t Iris_ModuleLoad(Iris* iris, Iris_ImprtKind kind, const Iris_String* path)
{
  Iris_Module module = {0};
  Iris_String full_path = Iris_ModuleNewPath(path, kind != IMPRT_MOD);

  if((module.id = Iris_ModuleIsLoaded(iris, &full_path)) == IRIS_MODULE_INVALID_ID)
  {
    Iris_ModuleNew(iris, &full_path, &module);

    Iris_LexerNew(&module);
    Iris_LexerTokenize(&module);

    Iris_ParserNew(&module);
    Iris_ParserParse(iris, &module);
    Iris_ParserResolve(&module);

    if(!Iris_ArrayHasCap(iris->modules)) Iris_ArrayRealloc(iris->modules, iris->modules.cap * 2);
    if(!iris->modules.buff) Iris_Panic("could not expand modules buffer");
    Iris_ArrayPush(iris->modules, module);

    return module.id;
  }

  return module.id;
}
