#include "iris/module.h"
#include "iris/lexer.h"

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

static Iris_String Iris_ModuleNewPath(Iris* iris, const Iris_String* path, bool_t is_native)
{
  Iris_String full_path = {0};
  bool_t should_append_extension = false;
  static char_t buff[IRIS_MODULE_PATH_BUFF_SIZE] = {0};

  // TODO: Maybe write custom getcwd that returns the size of cwd, so we don't need to do extra strlen call.
  if(!getcwd(buff, IRIS_MODULE_PATH_BUFF_SIZE)) Iris_Panic("could not get current working directory");

  full_path.cap += path->len + Iris_As(size_t, strlen(buff) - 1);

  if(!Iris_IsValidFile(path->buff, path->len))
  {
    should_append_extension = true;
    full_path.cap += 1;
    
    if(is_native)
      full_path.cap += sizeof(IRIS_DLL_EXTENSION) - 1;
    else
      full_path.cap += sizeof(IRIS_EXTENSION) - 1;
  }

  if(full_path.cap > IRIS_MODULE_PATH_BUFF_SIZE) Iris_Panic("path to the module is to long, max supported length is %i", IRIS_MODULE_PATH_BUFF_SIZE);
  
  full_path.buff = Iris_ArenaAlloc(iris->mem, full_path.cap);
  if(!full_path.buff) Iris_Panic("could not allocate path buffer");
  Iris_StringAppend(&full_path, buff);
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
  Iris_Node* root = null;
  Iris_Node* imprt = null;
  Iris_Module module = {0};
  Iris_String full_path = Iris_ModuleNewPath(iris, path, kind != IMPRT_MOD);
  size_t dep = 0;

  if((module.id = Iris_ModuleIsLoaded(iris, &full_path)) == IRIS_MODULE_INVALID_ID)
  {
    if(!Iris_ArrayHasCap(iris->modules))
    {
      Iris_ArrayRealloc(iris->modules, iris->modules.cap * 2);
      if(!iris->modules.buff) Iris_Panic("could not expand modules buffer");
    }
    
    Iris_ModuleNew(iris, &full_path, &module);

    Iris_LexerNew(&module);
    Iris_LexerTokenize(&module);

    Iris_ParserNew(&module);
    Iris_ParserParse(iris, &module);

    root = module.parser.root;
    
    for(size_t i = 0; i < root->as.body.nodes.len; i++)
    {
      imprt = root->as.body.nodes.buff[i];
      if(imprt->kind != NODE_IMPRT) break;

      dep = Iris_ModuleLoad(iris, imprt->as.imprt.kind, &imprt->as.imprt.path);
      if(!Iris_ArrayHasCap(module.deps)) Iris_ArrayRealloc(module.deps, module.deps.cap * 2);
      if(!module.deps.buff) Iris_Panic("could not expand dependencies buffer");
      Iris_ArrayPush(module.deps, dep);
    }
    
    Iris_ArrayPush(iris->modules, module);
    return module.id;
  }

  return module.id;
}
