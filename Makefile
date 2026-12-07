CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Werror -pedantic
tariff: tariff.cpp
	$(CXX) $(CXXFLAGS) tariff.cpp -o tariff
.PHONY: test clean
test: tariff
	sh tests/cli.sh ./tariff
clean:
	rm -f tariff
