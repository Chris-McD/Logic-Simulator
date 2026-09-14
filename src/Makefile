# ----------------------------
#  Author : Brysen Landis
# ----------------------------
CXX      = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -g

HEADERS = utils.h component.h net.h gate.h pin.h circuit.h

sim: main.cpp $(HEADERS)
	$(CXX) $(CXXFLAGS) -o sim main.cpp

clean:
	rm -f sim

.PHONY: clean
