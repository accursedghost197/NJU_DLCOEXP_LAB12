CC ?= cc
CFLAGS = -std=c11 -Wall -Wextra -Werror
FW = ../../firmware
.PHONY: check
check: editor_test terminal_test net_test fs_test player_test ask_test boot_test calc_test perf_test desktop_test
	./editor_test
	./terminal_test
	./net_test
	./fs_test
	./player_test
	./ask_test
	./boot_test
	./calc_test
	./perf_test
	./desktop_test

desktop_test: desktop_test.c $(FW)/desktop.c $(FW)/desktop_art.h $(wildcard $(FW)/*.h)
	$(CC) $(CFLAGS) $< -o $@

perf_test: perf_test.c $(FW)/perf.c $(FW)/perf.h $(FW)/mmio.h $(FW)/net.h $(FW)/media.h $(FW)/terminal.h
	$(CC) $(CFLAGS) $< -o $@

calc_test: calc_test.c $(FW)/calc.c $(FW)/shell.h
	$(CC) $(CFLAGS) $< $(FW)/calc.c -o $@

editor_test: editor_test.c $(FW)/editor.c $(FW)/editor.h $(FW)/mmio.h
	$(CC) $(CFLAGS) $< $(FW)/editor.c -o $@
terminal_test: terminal_test.c $(FW)/terminal.c $(FW)/editor.c $(FW)/editor.h $(FW)/terminal.h $(FW)/mmio.h
	$(CC) $(CFLAGS) $< $(FW)/editor.c -o $@
net_test: net_test.c $(FW)/net.c $(FW)/net.h $(FW)/terminal.h $(FW)/mmio.h
	$(CC) $(CFLAGS) $< -o $@
fs_test: fs_test.c $(FW)/program.h $(FW)/fs.c $(FW)/fs.h $(FW)/editor.c $(FW)/editor.h $(FW)/terminal.c $(FW)/terminal.h $(FW)/net.h $(FW)/mmio.h
	$(CC) $(CFLAGS) $< $(FW)/editor.c -o $@
player_test: player_test.c $(FW)/media.c $(FW)/media.h $(FW)/net.h $(FW)/terminal.h $(FW)/fs.h $(FW)/mmio.h
	$(CC) $(CFLAGS) $< -o $@
ask_test: ask_test.c $(FW)/ask.c $(FW)/ask.h $(FW)/terminal.c $(FW)/editor.c $(FW)/editor.h $(FW)/net.h $(FW)/terminal.h $(FW)/fs.h $(FW)/mmio.h
	$(CC) $(CFLAGS) $< $(FW)/editor.c -o $@
boot_test: boot_test.c $(FW)/program.h $(FW)/boot.c $(FW)/boot.h $(FW)/ask.h $(FW)/fs.h $(FW)/net.h $(FW)/terminal.h $(FW)/mmio.h
	$(CC) $(CFLAGS) $< -o $@
