# Name of your executable (from add_executable in CMakeLists.txt)
TARGET = OpenGLApp

all:
	cmake -S . -B build
	cmake --build build

run: all
	./build/$(TARGET)