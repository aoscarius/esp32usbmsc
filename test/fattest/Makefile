CXX = g++
CXXFLAGS = -std=c++17 -Wall -O2 -I../../include
TARGET = fattest
BUILD_DIR = build
SRCS = ../../src/FAT12.cpp ../../src/FAT16.cpp main.cpp
OBJS = $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(notdir $(SRCS)))
BIN = $(BUILD_DIR)/$(TARGET)

all: $(BIN)

$(BUILD_DIR):
	mkdir $(BUILD_DIR)

$(BUILD_DIR)/FAT12.o: ../../src/FAT12.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD_DIR)/FAT16.o:../../src/FAT16.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD_DIR)/main.o: main.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BIN): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

clean:
	rmdir /s /q $(BUILD_DIR)
	