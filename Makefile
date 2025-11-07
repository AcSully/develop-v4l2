# Compiler and flags
CC = gcc
CCFLAGS = -Wall -I./libs/x264/include
CCFLAGS += -L./libs/x264/lib -lx264

# Target for compiling the executable
example-5: example-5.c
	$(CC) $(CCFLAGS) $^ -o $@ -lx264 -lm

# Clean target to remove generated files
clean:
	rm -f example-5
