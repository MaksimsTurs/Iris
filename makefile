EXE  := irisc
CC   := clang
Type ?= Debug

CFLAGS := -std=c99
CFLAGS += -I.
CFLAGS += -Wpedantic
CFLAGS += -Wextra
CFLAGS += -Wall
CFLAGS += -Wstrict-prototypes
CFLAGS += -Wswitch-default
CFLAGS += -Wswitch-enum
CFLAGS += -Wshadow
CFLAGS += -Wunused-macros
CFLAGS += -Wunused
CFLAGS += -Wundef
CFLAGS += -Wconversion
CFLAGS += -march=native -mtune=native

COBJS	:= bin/objs/main.o
COBJS	+= bin/objs/cli.o
COBJS	+= bin/objs/iris.o
COBJS	+= bin/objs/mem.o
COBJS	+= bin/objs/utils.o
COBJS	+= bin/objs/lexer.o
COBJS	+= bin/objs/parser.o
COBJS	+= bin/objs/sema.o
COBJS	+= bin/objs/codegen.o
COBJS	+= bin/objs/module.o

ifeq ($(Type), Debug)
	CFLAGS += -O0 -ggdb
else ifeq ($(Type), Release)
	CFLAGS += -O3 -fomit-frame-pointer -fno-stack-protector
endif

all: make_dirs $(EXE)

$(EXE): $(COBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(COBJS) -o $@ $(CLIBS)
	mv $@ bin/$@

bin/objs/%.o: src/%.c
	$(CC) $(CFLAGS) $(LDFLAGS) -c $< -o $@

make_qbe:
	cd deps/qbe && make -j8 && cd ../..
	mv deps/qbe/qbe bin/qbe

make_dirs:
	mkdir bin -p
	mkdir bin/objs -p

cleanup:
	rm -rf bin
	cd deps/qbe && make cleanup && cd ../..
