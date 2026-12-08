
CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -fPIC
LDFLAGS =

.PHONY: all test clean

all: liballocator.so testharness

# Compile allocator as a shared library
liballocator.so: allocator.c allocator.h
	$(CC) $(CFLAGS) -shared -o liballocator.so allocator.c

# Compile the supplied test harness
testharness: testharness.c allocator.h liballocator.so
	$(CC) -Wall -Wextra -std=c11 -o testharness testharness.c -L. -lallocator -Wl,-rpath,'$$ORIGIN'

# Run the official test suite
test: all
	@for test in tests/*.test; do \
		echo "Running $$test"; \
		./testharness "$$test" || exit 1; \
	done

# Remove generated files
clean:
	rm -f liballocator.so testharness *.o
