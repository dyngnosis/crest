CC      = gcc
CFLAGS  = -std=c99 -Wall -Wextra -O2 -Isrc -D_POSIX_C_SOURCE=200809L
LDFLAGS = -lm

TARGET  = crest

SRCS    = src/main.c      \
          src/http.c      \
          src/handler.c   \
          src/detect.c    \
          src/msgpack.c   \
          src/cbor.c      \
          src/tlv.c       \
          src/convert.c   \
          src/schema.c    \
          src/inspect.c   \
          src/stream.c    \
          src/util.c      \
          src/value.c     \
          src/mp_bridge.c

OBJS    = $(SRCS:.c=.o)

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJS) $(TARGET)
