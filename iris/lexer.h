#ifndef H_IRIS_LEX
#define H_IRIS_LEX

#include "iris/module.h"

void_t        Iris_LexerNew(Iris_Module* module);
void_t        Iris_LexerTokenize(Iris_Module* module);
Iris_Token*   Iris_LexerConsumeToken(Iris_Module* module);
Iris_Token*   Iris_LexerPickToken(Iris_Module* module, size_t offset);
void_t        Iris_LexerDump(const Iris_Module* module);
void_t        Iris_LexerPrint(const Iris_Token* token);
const char_t* Iris_LexerTokenKindToString(Iris_TokenKind kind);

#endif
