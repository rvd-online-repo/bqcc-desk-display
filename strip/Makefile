# Desk strip: clock / weather / calendar widgets for a 1600x600 screen.
#
#   make            host build (macOS/Linux) with an SDL window + snapshot mode
#   make preview    render build/preview.png from built-in sample data
#   make run        open the SDL window with live data (config: strip.conf)
#   make TARGET=fbdev CC=riscv64-unknown-linux-gnu-gcc   build for the board (fbdev + evdev)

TARGET ?= sdl
BUILD  := build/$(TARGET)
BIN    := $(BUILD)/strip

LVGL_DIR := third_party/lvgl
LVGL_SRC := $(shell find $(LVGL_DIR)/src -name '*.c')
APP_SRC  := $(wildcard src/*.c) third_party/cjson/cJSON.c

CFLAGS  ?= -O2 -g
CFLAGS  += -std=gnu11 -Wall -Wno-unused-parameter -MMD -MP \
           -DLV_CONF_INCLUDE_SIMPLE -Isrc -Ithird_party -I$(LVGL_DIR)
LDLIBS  += -lpthread -lm
ifeq ($(NO_CURL),1)
  CFLAGS += -DSTRIP_NO_CURL      # local files only (board image without libcurl yet)
else
  LDLIBS += -lcurl
endif

ifeq ($(TARGET),sdl)
  CFLAGS += -DSTRIP_SDL $(shell pkg-config --cflags sdl2) -I$(shell brew --prefix 2>/dev/null)/include
  LDLIBS += $(shell pkg-config --libs sdl2)
else ifeq ($(TARGET),fbdev)
  CFLAGS += -DSTRIP_FBDEV
else
  $(error TARGET must be sdl or fbdev)
endif

OBJ := $(patsubst %.c,$(BUILD)/%.o,$(APP_SRC) $(LVGL_SRC))

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) -o $@ $^ $(LDFLAGS) $(LDLIBS)

$(BUILD)/%.o: %.c src/lv_conf.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

-include $(OBJ:.o=.d)

preview: $(BIN)
	$(BIN) --mock --at "2026-12-01 14:37" --snapshot build/preview.ppm
	sips -s format png build/preview.ppm --out build/preview.png >/dev/null
	@echo "→ build/preview.png"

run: $(BIN)
	$(BIN) --config strip.conf

clean:
	rm -rf build

.PHONY: all preview run clean
