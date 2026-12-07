#include "iris/utils.h"

bool_t Iris_IsValidFile(const char_t* path, size_t len)
{
  if(len < 5) return false;
  return Iris_StrnCmp((path + (len - 4)), IRIS_EXTENSION, 4);
}

Iris_Source Iris_LoadSource(Iris_Arena* arena, const Iris_String* path)
{
  Iris_Source src = {0};
  FILE* file = fopen(Iris_StringToCString(Iris_As(Iris_String*, path)), "rb");

  if(!file) Iris_Panic("could not open \"%.*s\"", Iris_As(i32_t, path->len), path->buff);

  fseek(file, 0, SEEK_END);
  src.cap = Iris_As(size_t, ftell(file));
  src.len = src.cap;
  fseek(file, 0, SEEK_SET);

  src.buff = Iris_ArenaAlloc(arena, src.cap);
  if(!src.buff) Iris_Panic("could not allocate buffer for module \"%.*s\"", Iris_As(i32_t, path->len), path->buff);
  src.path = *path;

  fread(src.buff, sizeof(char_t), src.cap, file);
  fclose(file);
  
  return src;
}

void_t Iris_DumpSource(const Iris_Source* src)
{
  for(size_t i = 0; i < src->len; i++) printf("%c", src->buff[i]);
  printf("\n");
}

bool_t Iris_StrnCmp(const char_t* sa, const char_t* sb, size_t len)
{
  if(sa == sb) return true;
  for(size_t i = 0; i < len; i++) if(sa[i] != sb[i]) return false;
  return true;
}

Iris_String Iris_StringNew(char_t* str)
{
  Iris_String string = {0};
  
  string.len = strlen(str);
  string.cap = string.len * 2;
  string.buff = malloc(string.cap);
  memcpy(string.buff, str, string.len);

  return string;
}

char_t* Iris_StringToCString(Iris_String* str)
{
  str->buff[str->len] = '\0';
  return str->buff;
}

void_t Iris_StringAppend(Iris_String *str, const char_t *val)
{
  const size_t len = strlen(val);
  
  if(len + str->len >= str->cap)
  {
    str->cap *= 2;
    str->buff = realloc(str->buff, str->cap);
  }
  
  memcpy(str->buff + str->len, val, len);
  str->len += len;
}

void_t Iris_StringAppendWithLen(Iris_String* str, char_t* val, size_t len)
{
  if(len + str->len >= str->cap)
  {
    str->cap *= 2;
    str->buff = realloc(str->buff, str->cap);
  }

  memcpy(str->buff + str->len, val, len);
  str->len += len;
}
