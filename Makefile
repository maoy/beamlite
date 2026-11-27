# BeamLite. `make` builds ./beamlite, `make test` runs the headless checks. See tools/check.sh for the
# before/after comparison used when changing code that should not change behaviour.
CC      ?= cc
CFLAGS  ?= -O3 -flto -std=c11 -Wall -DGL_SILENCE_DEPRECATION
BUILD   := build
RL      := third_party/raylib

ifeq ($(shell pkg-config --exists raylib 2>/dev/null && echo yes),yes)
RL_CFLAGS := $(shell pkg-config --cflags raylib)
RL_LIBS   := $(shell pkg-config --libs raylib)
RL_DEP    :=
else
RL_CFLAGS := -I$(RL)/src
RL_LIBS   := $(RL)/src/libraylib.a -framework Cocoa -framework IOKit -framework CoreVideo -framework OpenGL
RL_DEP    := $(RL)/src/libraylib.a
endif

SRC := $(sort $(shell find src -name '*.c'))
OBJ := $(SRC:%.c=$(BUILD)/%.o)

.PHONY: all test clean
all: beamlite

beamlite: $(OBJ)
	$(CC) $(CFLAGS) $(OBJ) $(RL_LIBS) -lm -o $@

$(BUILD)/%.o: %.c | $(RL_DEP)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Isrc $(RL_CFLAGS) -MMD -MP -c $< -o $@

-include $(OBJ:.o=.d)

# raylib is fetched and built once if Homebrew doesn't provide it
$(RL)/src/libraylib.a:
	@echo ">> raylib not found via Homebrew — building raylib 5.5 from source (one time, ~1 min)"
	mkdir -p third_party
	[ -d $(RL) ] || git clone --depth 1 --branch 5.5 https://github.com/raysan5/raylib.git $(RL)
	$(MAKE) -C $(RL)/src PLATFORM=PLATFORM_DESKTOP

# ---- headless tests: the simulation and the synthesiser, no window or raylib needed
SIM_SRC := $(sort $(wildcard src/sim/*.c src/maps/*.c))
AUDIO_SRC := $(sort $(wildcard src/audio/*.c))

$(BUILD)/test_physics: tests/test_physics.c tests/check.h $(SIM_SRC) $(shell find src -name '*.h')
	@mkdir -p $(BUILD)
	$(CC) -O2 -flto -std=c11 -Isrc tests/test_physics.c $(SIM_SRC) -lm -lpthread -o $@

$(BUILD)/test_world: tests/test_world.c tests/check.h $(SIM_SRC) $(shell find src -name '*.h')
	@mkdir -p $(BUILD)
	$(CC) -O2 -flto -std=c11 -Isrc tests/test_world.c $(SIM_SRC) -lm -lpthread -o $@

$(BUILD)/test_audio: tests/test_audio.c $(AUDIO_SRC) $(shell find src -name '*.h')
	@mkdir -p $(BUILD)
	$(CC) -O2 -std=c11 -Isrc -DAUDIO_HEADLESS tests/test_audio.c $(AUDIO_SRC) -lm -o $@

$(BUILD)/pngdiff: tools/pngdiff.c | $(RL_DEP)
	@mkdir -p $(BUILD)
	$(CC) -O2 -std=c11 $(RL_CFLAGS) $< $(RL_LIBS) -lm -o $@

# the lighting passes, drawn for real: needs a display, so it is not part of `make test`
RENDER_OBJ := $(patsubst %.c,$(BUILD)/%.o,src/gfx/post.c src/gfx/env.c $(wildcard src/gfx/shaders/*.c))
$(BUILD)/test_render: tests/test_render.c $(RENDER_OBJ)
	$(CC) $(CFLAGS) -Isrc $(RL_CFLAGS) $< $(RENDER_OBJ) $(RL_LIBS) -lm -o $@

test-render: $(BUILD)/test_render
	@command -v caffeinate >/dev/null && caffeinate -u -t 1; ./$(BUILD)/test_render

.PHONY: test-render

# keys pressed in the real game, and what they did: also needs a display
test-controls: beamlite
	./tests/test_controls.sh
.PHONY: test-controls
test: $(BUILD)/test_physics $(BUILD)/test_world $(BUILD)/test_audio
	cd $(BUILD) && ./test_world && ./test_physics && ./test_audio

clean:
	rm -rf $(BUILD)/src $(BUILD)/test_physics $(BUILD)/test_world $(BUILD)/test_audio $(BUILD)/test_render $(BUILD)/pngdiff beamlite
