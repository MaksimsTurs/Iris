#include "iris/utils.h"
#include "iris/lexer.h"

bool_t Iris_IsSource(const char_t* modulepath)
{
  u64_t len = strlen(modulepath);
  if(len < 5) return false;
  return Iris_StrnCmp((modulepath + (len - 4)), IRIS_EXTENSION, 4);
}

Iris_Source Iris_LoadSource(const char_t* modulepath)
{
  Iris_Source src = {0};
  FILE* file = fopen(modulepath, "rb");
  u64_t len = 0;

  if(!file) Iris_Panic("could not open \"%s\"", modulepath);

  fseek(file, 0, SEEK_END);
  len = Iris_As(u64_t, ftell(file));
  fseek(file, 0, SEEK_SET);

  Iris_ArrayNew(src, len);
  src.len = len;
  if(!src.buff) Iris_Panic("could not allocate buffer for module \"%s\"", modulepath);
  src.path = Iris_As(char_t*, modulepath);

  fread(src.buff, sizeof(char_t), src.len, file);
  fclose(file);
  
  return src;
}

void_t Iris_DumpSource(const char_t* code, i64_t len)
{
  for(i64_t i = 0; i < len; i++) printf("%c", code[i]);
  printf("\n");
}

bool_t Iris_StrnCmp(const char_t* sa, const char_t* sb, i64_t len)
{
  if(sa == sb) return true;
  for (i64_t i = 0; i < len; i++) if(sa[i] != sb[i]) return false;
  return true;
}
