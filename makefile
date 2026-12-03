EXE		 := irisc
CC		 := clang
Type	 ?= Debug

CFLAGS := -std=c99
CFLAGS += -Wextra
CFLAGS += -Wall
CFLAGS += -Wfloat-equal
CFLAGS += -Wunreachable-code
CFLAGS += -Wstrict-prototypes
CFLAGS += -Wswitch-default
CFLAGS += -Wswitch-enum
CFLAGS += -Winline
CFLAGS += -Wshadow
CFLAGS += -Wundef
CFLAGS += -Wconversion
CFLAGS += -I.
CFLAGS += -march=native -mtune=native

COBJS	:= ./bin/objs/main.o
COBJS	+= ./bin/objs/iris.o
COBJS	+= ./bin/objs/mem.o
COBJS	+= ./bin/objs/utils.o
COBJS	+= ./bin/objs/lexer.o
COBJS	+= ./bin/objs/parser.o
COBJS	+= ./bin/objs/semantic.o
COBJS	+= ./bin/objs/bytecode.o
COBJS	+= ./bin/objs/module.o
COBJS	+= ./bin/objs/vm.o

CLIBS	:=

ifeq ($(Type), Debug)
	CFLAGS += -O0 -ggdb
	# CFLAGS += -fsanitize=address
	# CFLAGS += -fsanitize=undefined
else ifeq ($(Type), Release)
	CFLAGS += -O2 -flto=full 
	CFLAGS += -fomit-frame-pointer -fstrict-aliasing -funroll-loops -fvectorize -fvisibility=hidden -fno-plt -fno-semantic-interposition -fno-math-errno
endif

all: cleanup make_dirs make_irisc

cleanup:
	rm -rf bin
	rm -rf bin/irisc

make_dirs:
	mkdir bin -p
	mkdir bin/objs -p

make_irisc: $(COBJS)
	$(CC) $(CFLAGS) $(COBJS) -o $(EXE) $(CLIBS)
	mv irisc bin/irisc
ifeq ($(Type), Release)
	strip --strip-all bin/irisc
endif

bin/objs/%.o: src/%.c
	$(CC) $(CFLAGS) -c $< -o $@
