CXX ?= clang++
ARCH ?= $(shell uname -m)
ifneq ($(filter arm64 aarch64,$(ARCH)),)
NATIVE = -mcpu=native
else
NATIVE = -march=native
endif
PROFDATA ?= $(shell command -v llvm-profdata 2>/dev/null || echo xcrun llvm-profdata)
EXTRA ?=
CXXFLAGS = -std=c++20 -Wno-c23-extensions -O3 $(NATIVE) -flto -DNDEBUG -Wall -Wextra -pthread $(EXTRA)
LDFLAGS ?=
ifeq ($(OS),Windows_NT)
LIBS = -lws2_32
endif
SRCS = $(wildcard src/*.cpp)
HDRS = $(wildcard src/*.h)
OUT ?= bilota
EMDASH := $(shell printf '\342\200\224')

$(OUT): $(SRCS) $(HDRS) nets/bilota.nnue ui/play.html
	$(CXX) $(CXXFLAGS) -o $@ $(SRCS) $(LDFLAGS) $(LIBS)

pgo: $(SRCS) $(HDRS)
	$(CXX) $(CXXFLAGS) -fprofile-instr-generate -o $(OUT)-profile $(SRCS) $(LIBS)
	LLVM_PROFILE_FILE=$(OUT).profraw ./$(OUT)-profile bench
	$(PROFDATA) merge -o $(OUT).profdata $(OUT).profraw
	$(CXX) $(CXXFLAGS) -fprofile-instr-use=$(OUT).profdata -o $(OUT) $(SRCS) $(LIBS)
	rm -f $(OUT)-profile $(OUT).profraw $(OUT).profdata

check:
	@! grep -n '$(EMDASH)' src/* Makefile *.md docs/*.md scripts/*.sh scripts/*.py ui/*
	@! grep -nE '//|/\*([^*]|$$)' src/*
	@! grep -nE '^\s*#($$|[^!])' scripts/*.sh scripts/*.py

test: $(OUT)
	@./$(OUT) selftest
	@./scripts/test_move_generation.sh ./$(OUT)
	@./scripts/test_uci.sh ./$(OUT)

docs:
	mkdocs build --strict

debug:
	$(MAKE) OUT=bilota-debug EXTRA="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all" test
	./bilota-debug bench

clean:
	rm -f bilota bilota-*

.PHONY: pgo check test docs debug clean
