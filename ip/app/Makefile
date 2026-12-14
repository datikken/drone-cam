CC       ?= cc
PKG_CONFIG ?= pkg-config

GTK_PKG   = gtk+-3.0
GST_PKG   = gstreamer-1.0

CFLAGS   ?= -O2 -g
WARNFLAGS = -Wall -Wextra
CFLAGS   += $(shell $(PKG_CONFIG) --cflags $(GTK_PKG) $(GST_PKG))
LIBS      = $(shell $(PKG_CONFIG) --libs $(GTK_PKG) $(GST_PKG))

TARGET = drone-cam-viewer
SRC    = main.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) $(WARNFLAGS) -o $@ $(SRC) $(LIBS)

clean:
	rm -f $(TARGET)

.PHONY: all clean
