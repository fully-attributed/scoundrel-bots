# make                    builds ./scoundrel
# make -j4 test           checks the rules and the bots (about a minute)
# make build/solve        builds one of the experiments (see experiments/)
# make experiments        builds all of them
NATIVE := $(if $(filter arm64 aarch64,$(shell uname -m)),-mcpu=native,-march=native)
CXXFLAGS ?= -O3 $(NATIVE) -Wall -Wextra
BUILD = $(CXX) -std=c++20 $(CXXFLAGS) -Isrc -pthread -o $@ $<
ENGINE = $(wildcard src/*.hpp bots/*.hpp)
EXPERIMENTS = $(patsubst experiments/%.cpp,build/%,$(wildcard experiments/*.cpp))

scoundrel: src/main.cpp $(ENGINE)
	$(BUILD)
experiments: $(EXPERIMENTS)
build/%: experiments/%.cpp $(ENGINE)
	@mkdir -p build
	$(BUILD)
build/%: checks/%.cpp $(ENGINE)
	@mkdir -p build
	$(BUILD)
test: check_rules check_greedy check_python_bot check_endgame check_rating
check_rules: scoundrel build/potion_bonus
	build/potion_bonus
	python3 checks/check.py
check_greedy check_python_bot check_rating: scoundrel
	python3 checks/$@.py
check_endgame: build/stronger
	python3 checks/check_endgame.py 100
clean:
	rm -rf scoundrel build
.PHONY: experiments test clean check_rules check_greedy check_python_bot check_endgame check_rating
