#include "iris/utils.h"

bool_t Iris_IsValidFile(const char_t* path, i64_t len)
{
  if(len < 5) return false;
  return Iris_StrnCmp((path + (len - 4)), IRIS_EXTENSION, 4);
}

Iris_Source Iris_LoadSource(Iris_Arena* arena, const Iris_String* path)
{
  Iris_Source src = {0};
  FILE* file = fopen(path->buff, "rb");

  if(!file) Iris_Panic("could not open \"%.*s\"", path->len, path->buff);

  fseek(file, 0, SEEK_END);
  src.cap = Iris_As(i64_t, ftell(file));
  src.len = src.cap;
  fseek(file, 0, SEEK_SET);

  src.buff = Iris_ArenaAlloc(arena, src.cap);
  if(!src.buff) Iris_Panic("could not allocate buffer for module \"%.*s\"", path->len, path->buff);
  src.path = *path;

  fread(src.buff, sizeof(char_t), src.cap, file);
  fclose(file);
  
  return src;
}

Iris_String Iris_StringNew(char_t* str)
{
  Iris_String string = {0};
  string.len = strlen(str) - 1;
  string.cap = string.len * 2;
  string.buff = malloc(string.cap);
  memcpy(string.buff, str, string.len);
  return string;
}

void_t Iris_DumpSource(const Iris_Source* src)
{
  for(i64_t i = 0; i < src->len; i++) printf("%c", src->buff[i]);
  printf("\n");
}

bool_t Iris_StrnCmp(const char_t* sa, const char_t* sb, i64_t len)
{
  if(sa == sb) return true;
  for(i64_t i = 0; i < len; i++) if(sa[i] != sb[i]) return false;
  return true;
}

void_t Iris_StringAppend(Iris_String *str, const char_t *val)
{
  const i64_t len = strlen(val);
  strncpy(str->buff + str->len, val, len);
  str->len += len;
}

void_t Iris_StringAppendWithLen(Iris_String* str, char_t* val, i64_t len)
{
  strncpy(str->buff + str->len, val, len);
  str->len += len;
}
