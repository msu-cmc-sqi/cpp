# OrderDesk (C++) — Navicon AI Fest 2026, кейс 03
#
#   make            — собрать build/orderdesk и build/test_engine
#   make test       — прогнать 59 проверок ядра
#   make run        — демо-сценарий защиты
#   make clean
CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra
BUILD    := build
CPP      := cpp

OBJS_COMMON = $(CPP)/engine.cpp $(CPP)/llm.cpp
HDRS        = $(CPP)/engine.h $(CPP)/text.h $(CPP)/data.h $(CPP)/json.h $(CPP)/llm.h

all: $(BUILD)/orderdesk $(BUILD)/test_engine $(BUILD)/test_llm $(BUILD)/test_state

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/orderdesk: $(CPP)/main.cpp $(OBJS_COMMON) $(HDRS) | $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ $(CPP)/main.cpp $(OBJS_COMMON)

$(BUILD)/test_engine: $(CPP)/test_engine.cpp $(OBJS_COMMON) $(HDRS) | $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ $(CPP)/test_engine.cpp $(OBJS_COMMON)

$(BUILD)/test_llm: $(CPP)/test_llm.cpp $(OBJS_COMMON) $(HDRS) | $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ $(CPP)/test_llm.cpp $(OBJS_COMMON)

$(BUILD)/test_state: $(CPP)/test_state.cpp $(OBJS_COMMON) $(HDRS) | $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ $(CPP)/test_state.cpp $(OBJS_COMMON)

test: $(BUILD)/test_engine
	$(BUILD)/test_engine app/data.json

test-llm: $(BUILD)/test_llm
	$(BUILD)/test_llm app/data.json

test-state: $(BUILD)/test_state
	$(BUILD)/test_state app/data.json

test-all: test test-llm test-state

run: $(BUILD)/orderdesk
	$(BUILD)/orderdesk demo

run-llm: $(BUILD)/orderdesk
	$(BUILD)/orderdesk --llm demo

clean:
	rm -rf $(BUILD)

.PHONY: all test test-llm test-state test-all run run-llm clean
