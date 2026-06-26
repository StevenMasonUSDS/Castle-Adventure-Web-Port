XCODE_DEV = /Applications/Xcode.app/Contents/Developer
CXX       = $(XCODE_DEV)/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang++
SDK       = $(XCODE_DEV)/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk
CXXFLAGS = -std=c++14 -isysroot $(SDK) \
           -Wall -Wno-unused-variable -Wno-unused-function \
           -Wno-deprecated-declarations -Wno-writable-strings -Wno-char-subscripts \
           -I./Source -I/opt/homebrew/include \
           -D_THREAD_SAFE
LDFLAGS  = $(shell sdl2-config --libs) \
           -L/opt/homebrew/lib -lSDL2_ttf -lSDL2_image

SRCS = Source/Castle.cpp
BIN  = castle

# ── Native macOS build ──────────────────────────────────────────────
.PHONY: native
native: $(SRCS)
	$(CXX) $(CXXFLAGS) -o $(BIN) $(SRCS) $(LDFLAGS)

# ── Browser build via Emscripten ────────────────────────────────────
EMFLAGS = -s USE_SDL=2 -s USE_SDL_TTF=2 -s USE_SDL_IMAGE=2 \
          -s SDL2_IMAGE_FORMATS='["bmp"]' \
          -s ALLOW_MEMORY_GROWTH=1 \
          --preload-file data/

.PHONY: web
web: $(SRCS)
	emcc -std=c++14 -I./Source $(EMFLAGS) -o castle.html $(SRCS)

.PHONY: clean
clean:
	rm -f $(BIN) castle.html castle.js castle.wasm castle.data
