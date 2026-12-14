CXX        ?= c++
PKG_CONFIG ?= pkg-config

GTK_PKG = gtk+-3.0
GST_PKG = gstreamer-1.0

CXXFLAGS ?= -O2 -g -std=c++11
WARNFLAGS = -Wall -Wextra
CXXFLAGS += $(shell $(PKG_CONFIG) --cflags $(GTK_PKG) $(GST_PKG))
LIBS      = $(shell $(PKG_CONFIG) --libs $(GTK_PKG) $(GST_PKG))

# Windows (MSYS2/MinGW): build a .exe with the GUI subsystem.
ifeq ($(OS),Windows_NT)
  EXE = .exe
  GUI_LDFLAGS = -mwindows
  RUN_CMD = run.cmd
else
  EXE =
  GUI_LDFLAGS =
  RUN_CMD = ./run.sh
endif

SRCDIR   = src
TESTDIR  = tests

TARGET = drone-cam-viewer$(EXE)
SRC    = main.cpp App.cpp MainWindow.cpp VideoPipeline.cpp GstRecorder.cpp Settings.cpp
OBJ    = $(addprefix $(SRCDIR)/, $(SRC:.cpp=.o))
HDR    = $(addprefix $(SRCDIR)/, App.h MainWindow.h VideoPipeline.h GstRecorder.h Settings.h gst_helpers.h FileUtils.h)

TEST_TARGET = $(TESTDIR)/run_tests$(EXE)
TEST_SRC    = test_main.cpp test_settings.cpp test_file_utils.cpp
TEST_OBJ    = $(addprefix $(TESTDIR)/, $(TEST_SRC:.cpp=.o))

all: $(TARGET)

run: $(TARGET)
	$(RUN_CMD)

$(TARGET): $(OBJ)
	$(CXX) $(CXXFLAGS) $(WARNFLAGS) -o $@ $(OBJ) $(LIBS) $(GUI_LDFLAGS)

$(SRCDIR)/%.o: $(SRCDIR)/%.cpp $(HDR)
	$(CXX) $(CXXFLAGS) $(WARNFLAGS) -c -o $@ $<

# ---- tests (pure C++ logic; no GTK/GStreamer runtime required) ----
test: $(TEST_TARGET)
	./$(TEST_TARGET)

$(TEST_TARGET): $(TEST_OBJ) $(SRCDIR)/Settings.o
	$(CXX) $(CXXFLAGS) $(WARNFLAGS) -o $@ $(TEST_OBJ) $(SRCDIR)/Settings.o

$(TESTDIR)/%.o: $(TESTDIR)/%.cpp $(HDR) $(TESTDIR)/TestHarness.h
	$(CXX) $(CXXFLAGS) $(WARNFLAGS) -I$(SRCDIR) -I$(TESTDIR) -c -o $@ $<

clean:
	rm -f $(TARGET) $(OBJ) $(TEST_TARGET) $(TEST_OBJ)

.PHONY: all clean test run
