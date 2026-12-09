CXX ?= clang++
ARCH ?= $(shell uname -m)
ifneq ($(filter arm64 aarch64,$(ARCH)),)
NATIVE = -mcpu=native
else
NATIVE = -march=native
endif
PROFDATA ?= $(shell command -v llvm-profdata 2>/dev/null || echo xcrun llvm-profdata)
CXXFLAGS = -std=c++20 -O3 $(NATIVE) -flto -DNDEBUG -Wall -Wextra -pthread
LDFLAGS ?=
SRCS = $(wildcard src/*.cpp)
HDRS = $(wildcard src/*.h)
OUT ?= bilota
EMDASH := $(shell printf '\342\200\224')

$(OUT): $(SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) -o $@ $(SRCS) $(LDFLAGS)

pgo: $(SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) -fprofile-instr-generate -o $(OUT)-profile $(SRCS)
	LLVM_PROFILE_FILE=$(OUT).profraw ./$(OUT)-profile bench
	$(PROFDATA) merge -o $(OUT).profdata $(OUT).profraw
	$(CXX) $(CXXFLAGS) -fprofile-instr-use=$(OUT).profdata -o $(OUT) $(SRCS)
	rm -f $(OUT)-profile $(OUT).profraw $(OUT).profdata

check:
	@! grep -n '$(EMDASH)' src/* Makefile *.md docs/*.md scripts/*.sh scripts/*.py
	@! grep -nE '//|/\*([^*]|$$)' src/*
	@! grep -nE '^\s*#($$|[^!])' scripts/*.sh scripts/*.py

test: $(OUT)
	@./$(OUT) selftest
	@./scripts/test_move_generation.sh ./$(OUT)
	@./scripts/test_uci.sh ./$(OUT)

clean:
	rm -f bilota bilota-*

.PHONY: pgo check test clean
