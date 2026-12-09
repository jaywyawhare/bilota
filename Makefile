CXX ?= clang++
CXXFLAGS = -std=c++20 -O3 -mcpu=native -flto -DNDEBUG -Wall -Wextra -pthread
SRCS = $(wildcard src/*.cpp)
HDRS = $(wildcard src/*.h)
OUT ?= bilota
EMDASH := $(shell printf '\342\200\224')

$(OUT): $(SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) -o $@ $(SRCS)

pgo: $(SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) -fprofile-instr-generate -o $(OUT)-profile $(SRCS)
	LLVM_PROFILE_FILE=$(OUT).profraw ./$(OUT)-profile bench
	xcrun llvm-profdata merge -o $(OUT).profdata $(OUT).profraw
	$(CXX) $(CXXFLAGS) -fprofile-instr-use=$(OUT).profdata -o $(OUT) $(SRCS)
	rm -f $(OUT)-profile $(OUT).profraw $(OUT).profdata

check:
	@! grep -n '$(EMDASH)' src/* Makefile *.md docs/*.md scripts/*.sh scripts/*.py
	@! grep -nE '//|/\*([^*]|$$)' src/*
	@! grep -nE '^\s*#($$|[^!])' scripts/*.sh scripts/*.py

test: $(OUT)
	@./scripts/test_move_generation.sh ./$(OUT)
	@./scripts/test_uci.sh ./$(OUT)

clean:
	rm -f bilota bilota-*

.PHONY: pgo check test clean
