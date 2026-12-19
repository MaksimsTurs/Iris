#include "iris/iris.h"
#include "iris/cli.h"

i32_t main(i32_t argc, char_t** args)
{
  Iris iris = {0};

  Iris_Cli(&iris, args, argc);
  Iris_Compile(&iris);

  return 0;
}
