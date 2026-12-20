#!/usr/bin/env bash
# Build the Fortbrew web preview into web/fortbrew.js + web/fortbrew.wasm.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

if ! command -v emcc >/dev/null 2>&1; then
  if [ -f /tmp/emsdk/emsdk_env.sh ]; then
    # shellcheck disable=SC1091
    source /tmp/emsdk/emsdk_env.sh >/dev/null 2>&1
  else
    echo "emcc was not found. Install Emscripten or add it to PATH." >&2
    exit 1
  fi
fi

EXPORTS="_fb_web_init,_fb_web_set_input,_fb_web_tick,_fb_web_render_rgba,_fb_web_rgba_buffer,_fb_web_audio_buffer,_fb_web_audio_mix,_fb_web_state,_fb_web_join_code,_fb_web_room_code_str,_fb_web_debug_info,_fb_web_server_count,_fb_web_server_code"

emcc -std=c99 -O2 \
  -Isrc \
  src/api.c src/fb.c src/render.c src/hero.c src/audio.c src/generated_audio.c \
  src/net.c src/transport_web.c src/game.c src/game_online.c src/game_render.c \
  -o web/fortbrew.js \
  -sMODULARIZE=1 -sEXPORT_NAME=FortbrewModule \
  -sENVIRONMENT=web -sALLOW_MEMORY_GROWTH=0 -sINITIAL_MEMORY=67108864 -sSTACK_SIZE=1048576 \
  -sFILESYSTEM=0 -sASSERTIONS=0 \
  -sEXPORTED_FUNCTIONS="$EXPORTS" \
  -sEXPORTED_RUNTIME_METHODS=ccall,UTF8ToString,HEAPU8,HEAPU16,HEAP16,HEAPF32 \
  -lm

echo "Built web/fortbrew.js and web/fortbrew.wasm"
ls -lh web/fortbrew.js web/fortbrew.wasm
