# ER75 Symulator - wlasny silnik (C++20, OpenGL 4.6, X11/EGL)
# Budowanie:   make -j8            (release)
#              make -j8 DEBUG=1    (debug, bez optymalizacji)
# Uruchomienie: ./build/er75sim     (opcje: --help)

CXX      ?= g++
BUILD    ?= build
TARGET   := $(BUILD)/er75sim

TP       := third_party
INCLUDES := -Isrc -I$(TP)/imgui -I$(TP)/imgui/backends -I$(TP)/cgltf -I$(TP)/stb -I$(TP)/glm -I$(TP)/miniaudio
DEFINES  := -DGLM_FORCE_RADIANS -DGLM_ENABLE_EXPERIMENTAL -DIMGUI_IMPL_OPENGL_LOADER_CUSTOM -DIMGUI_DISABLE_OBSOLETE_FUNCTIONS

ifeq ($(DEBUG),1)
  OPT := -O0 -g3 -DER75_DEBUG=1
else
  OPT := -O2 -g -DNDEBUG
endif

CXXFLAGS := -std=c++20 $(OPT) -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -MMD -MP $(INCLUDES) $(DEFINES)
TPFLAGS  := -std=c++20 $(OPT) -w -MMD -MP $(INCLUDES) $(DEFINES) -include src/gfx/gl.h
LDLIBS   := -lEGL -lOpenGL -lX11 -ldl -lpthread -lm

# --- Windows (MSYS2 MINGW64: pacman -S mingw-w64-x86_64-gcc make) ---
ifeq ($(OS),Windows_NT)
  TARGET   := $(BUILD)/MazovianRailway.exe
  CXXFLAGS := $(subst -std=c++20,-std=gnu++20,$(CXXFLAGS))
  TPFLAGS  := $(subst -std=c++20,-std=gnu++20,$(TPFLAGS))
  CXXFLAGS += -I$(TP)/gl -D_WIN32_WINNT=0x0601
  TPFLAGS  += -I$(TP)/gl
  LDLIBS   := -static -mwindows -lopengl32 -lgdi32 -luser32 -lole32 -lwinmm -lshell32 -lpthread
endif

# --- zrodla silnika (wszystkie .cpp w src/) ---
SRC := $(shell find src -name '*.cpp' | sort)
OBJ := $(SRC:%.cpp=$(BUILD)/%.o)

# --- biblioteki zewnetrzne ---
TP_SRC := $(TP)/imgui/imgui.cpp $(TP)/imgui/imgui_draw.cpp $(TP)/imgui/imgui_tables.cpp \
          $(TP)/imgui/imgui_widgets.cpp $(TP)/imgui/imgui_demo.cpp \
          $(TP)/imgui/backends/imgui_impl_opengl3.cpp
TP_OBJ := $(TP_SRC:%.cpp=$(BUILD)/%.o)

all: $(TARGET)

$(TARGET): $(OBJ) $(TP_OBJ)
	@mkdir -p $(dir $@)
	$(CXX) -o $@ $^ $(LDLIBS)
	@echo "==> zbudowano $@"

$(BUILD)/src/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/$(TP)/%.o: $(TP)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(TPFLAGS) -c $< -o $@

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf $(BUILD)

.PHONY: all run clean
-include $(OBJ:.o=.d) $(TP_OBJ:.o=.d)
