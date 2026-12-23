EMCC = em++
CXXFLAGS = -std=c++20 -O3 -Wall -Wextra -Wpedantic

birbal.exe: engine.cpp board.h search.h
	g++ $(CXXFLAGS) -march=native -static engine.cpp -o $@

birbal.js: engine.cpp board.h search.h
	$(EMCC) $(CXXFLAGS) engine.cpp -o $@ -sMODULARIZE -sEXPORT_NAME=Birbal -sSINGLE_FILE -sENVIRONMENT=web,node -sINITIAL_MEMORY=128MB -sSTACK_SIZE=8MB -sEXPORTED_FUNCTIONS=_think -sEXPORTED_RUNTIME_METHODS=ccall
