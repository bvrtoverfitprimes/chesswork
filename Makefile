CXX = g++
EMCC = em++
PYTHON = python
ARCH = native

FLAGS = -std=c++20 -O3 -Wall -Wextra -Wpedantic -Wno-c++26-extensions -Wno-psabi
SOURCES = $(wildcard src/*.h) $(wildcard networks/*.net)

TARGET_native = native
TARGET_avx2 = x86-64-v3
TARGET_x86-64 = x86-64

ifeq ($(OS),Windows_NT)
SUFFIX = .exe
endif
EXE = birbal$(SUFFIX)

$(EXE): src/main.cpp $(SOURCES)
	$(CXX) $(FLAGS) -march=$(TARGET_$(ARCH)) -Wa,-mbranches-within-32B-boundaries -Wa,-muse-unaligned-vector-move -static src/main.cpp -o $@

web: web/birbal.js

web/birbal.js: src/browser.cpp $(SOURCES)
	$(EMCC) $(FLAGS) -msimd128 src/browser.cpp -o $@ -sMODULARIZE -sEXPORT_NAME=Birbal -sSINGLE_FILE -sENVIRONMENT=web,node -sINITIAL_MEMORY=128MB -sSTACK_SIZE=8MB -sEXPORTED_FUNCTIONS=_think -sEXPORTED_RUNTIME_METHODS=ccall

test: $(EXE)
	$(PYTHON) tests/perft.py $(EXE)

.PHONY: web test
