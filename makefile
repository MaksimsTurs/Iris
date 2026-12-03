EXE			:= irisc
CC		 	:= clang
CFLAGS 	:= -Wfloat-equal \
				 	 -Wunreachable-code \
				 	 -Wstrict-prototypes \
				 	 -Wswitch-default \
				 	 -Wswitch-enum \
				 	 -Wextra \
					 -Winline \
				 	 -Wall \
				 	 -Wshadow \
				 	 -Wundef \
				 	 -Wconversion
CFLAGS	+= -I.
CFLAGS 	+= -march=native -mtune=native
COBJS	 	:= ./bin/objs/main.o \
					 ./bin/objs/iris.o \
					 ./bin/objs/mem.o \
					 ./bin/objs/utils.o \
					 ./bin/objs/lexer.o \
					 ./bin/objs/parser.o \
					 ./bin/objs/semantic.o \
					 ./bin/objs/bytecode.o \
					 ./bin/objs/module.o \
					 ./bin/objs/vm.o
CLIBS		:=

ifeq ($(Type), Debug)
	CFLAGS += -O0 -ggdb
	# CFLAGS += -fsanitize=address
	# CFLAGS += -fsanitize=undefined
else ($(Type), Release)
	CFLAGS += -O2 -flto=full -fomit-frame-pointer -fstrict-aliasing -funroll-loops -fvectorize -fvisibility=hidden -fno-plt -fno-semantic-interposition -fno-math-errno
endif

all: cleanup make_dirs make_irisc

cleanup:
	rm -rf bin
	rm -rf bin/irisc

make_dirs:
	mkdir bin -p
	mkdir bin/objs -p

make_std:
	cd std && make && cd ..

make_irisc: $(COBJS)
	$(CC) $(CFLAGS) $(COBJS) -o $(EXE) $(CLIBS)
	mv irisc bin/irisc
ifeq ($(Type), Release)
	strip --strip-all bin/irisc
endif

bin/objs/%.o: src/%.c
	$(CC) $(CFLAGS) -c $< -o $@
