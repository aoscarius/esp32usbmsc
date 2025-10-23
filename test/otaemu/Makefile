CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -O2
TARGET = otaemu
BUILD_DIR = build
SRC = main.cpp
OBJ = $(BUILD_DIR)/main.o
BIN = $(BUILD_DIR)/$(TARGET)

all: $(BIN)

$(BUILD_DIR):
	mkdir $(BUILD_DIR)

$(BUILD_DIR)/main.o: main.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BIN): $(OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $^

clean_win:
	rmdir /s /q $(BUILD_DIR)
	