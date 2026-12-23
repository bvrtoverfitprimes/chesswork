CXXFLAGS = -std=c++20 -O3 -march=native -Wall -Wextra -Wpedantic
LDFLAGS = -static

birbal.exe: $(wildcard *.cpp *.h)
	g++ $(CXXFLAGS) $(filter %.cpp,$^) -o $@ $(LDFLAGS)
