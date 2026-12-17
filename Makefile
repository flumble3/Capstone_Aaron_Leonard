CC ?= gcc

# ---------------------------------------------------------------------------
# Platform setup
#   Linux/macOS: raylib is found through pkg-config.
#   Windows (MinGW / w64devkit): links directly against raylib.dll, which must
#   sit next to the .exe. raylib.h 5.5 (matching that DLL) is bundled in
#   third_party/raylib; override with  make RAYLIB_INC=C:/path/to/include
# ---------------------------------------------------------------------------
ifeq ($(OS),Windows_NT)
    EXE          = .exe
    RAYLIB_INC  ?= third_party/raylib
    RAYLIB_CFLAGS = -I$(RAYLIB_INC)
    LDLIBS       = raylib.dll -lm
    SANITIZE     =
else
    EXE          =
    RAYLIB_CFLAGS = $(shell pkg-config --cflags raylib)
    LDLIBS       = $(shell pkg-config --libs raylib) -lm
    SANITIZE     = -fsanitize=address,undefined
endif

CFLAGS = -Wall -Wextra -Wpedantic -std=c11 -O2 $(RAYLIB_CFLAGS)

TARGET = game$(EXE)
SOURCES = main.c game.c player.c tilemap.c levelgen.c enemy.c projectile.c followcam.c \
          combat.c effects.c animation.c
OBJECTS = $(SOURCES:.c=.o)
HEADERS = game.h player.h tilemap.h levelgen.h enemy.h projectile.h followcam.h \
          combat.h effects.h animation.h rng.h

# Headless tests: no window needed. Linux builds use sanitizers to catch memory
# bugs (MinGW has no AddressSanitizer, so Windows builds skip them).
TEST_TARGET = tests/test_game$(EXE)
TEST_SOURCES = tests/test_game.c player.c tilemap.c levelgen.c enemy.c projectile.c followcam.c \
               combat.c effects.c animation.c
TEST_FLAGS = -Wall -Wextra -Wpedantic -std=c11 -O1 -g $(SANITIZE) -I. $(RAYLIB_CFLAGS)

.PHONY: all clean test

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CC) $(OBJECTS) -o $@ $(LDLIBS)

%.o: %.c $(HEADERS)
	$(CC) $(CFLAGS) -c $< -o $@

$(TEST_TARGET): $(TEST_SOURCES) $(HEADERS)
	$(CC) $(TEST_FLAGS) $(TEST_SOURCES) -o $@ $(LDLIBS)

test: $(TEST_TARGET)
	./$(TEST_TARGET)

clean:
	$(RM) $(OBJECTS) $(TARGET) $(TEST_TARGET)
