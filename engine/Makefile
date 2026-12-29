EMCC = em++
CXXFLAGS = -std=c++20 -O3 -Wall -Wextra -Wpedantic -Wno-c++26-extensions

birbal.exe: engine.cpp board.h search.h brain.net endgame.net polish.net
	g++ $(CXXFLAGS) -march=native -Wa,-mbranches-within-32B-boundaries -static engine.cpp -o $@

birbal.js: engine.cpp board.h search.h brain.net endgame.net polish.net
	$(EMCC) $(CXXFLAGS) -msimd128 engine.cpp -o $@ -sMODULARIZE -sEXPORT_NAME=Birbal -sSINGLE_FILE -sENVIRONMENT=web,node -sINITIAL_MEMORY=128MB -sSTACK_SIZE=8MB -sEXPORTED_FUNCTIONS=_think -sEXPORTED_RUNTIME_METHODS=ccall
