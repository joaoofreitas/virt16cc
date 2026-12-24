CFLAGS=-std=c11 -g -fno-common -Wall -Wno-switch

SRCS=$(wildcard *.c)
OBJS=$(SRCS:.c=.o)

chibicc: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(OBJS): chibicc.h

test: chibicc
	CXX="$(CXX)" sh test/virt16/run.sh

test-all: test

clean:
	rm -f chibicc $(OBJS)

.PHONY: test test-all clean
