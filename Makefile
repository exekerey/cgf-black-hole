# Name of your executable (from add_executable in CMakeLists.txt)
TARGET = main
BUILD_DIR = build

all: clean build run

build:
	@mkdir -p $(BUILD_DIR)
	@cd $(BUILD_DIR) && cmake .. && make

clean:
	@rm -rf $(BUILD_DIR)

run: 
	@./$(BUILD_DIR)/$(TARGET) &