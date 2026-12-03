# all of these can be over-ridden on the "make" command line if they don't suit your environment.
TOOL=mtdump
CFLAGS=-O2 -Wall -Wshadow -Wextra -pedantic -Woverflow -Wstrict-overflow
BIN=/usr/local/bin
INSTALL=install
CC=gcc

$(TOOL): $(TOOL).c ../../converters/support/tape_frame.h ../../converters/support/tpc_io.h ../../converters/support/tape_convert.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $(TOOL) $(TOOL).c $(LDLIBS)

.PHONY: clean install uninstall

clean:
	rm -f $(TOOL)

install: $(TOOL)
	$(INSTALL) -p -m u=rx,g=rx,o=rx $(TOOL) $(BIN)

uninstall:
	rm -f $(BIN)/$(TOOL)
