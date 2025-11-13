# Compiler and flags
CC = arm-none-linux-gnueabihf-gcc
CCFLAGS = -Wall -I./libs/x264/include
CCFLAGS += -L./libs/x264/lib

# Target for compiling the executable
example-5: example-5.c
	$(CC) $(CCFLAGS) $^ -o $@ -lx264 -lm -lpthread -ldl

# Clean target to remove generated files
clean:
	rm -f example-5
