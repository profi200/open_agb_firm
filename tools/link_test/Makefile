# Host test. Needs libmgba-dev and gba/linktest/linktest.gba.
ROM := ../../gba/linktest/linktest.gba

.PHONY: test clean
link_test: link_test.c ../../source/arm11/link_channel.c ../../include/link_proto.h ../../include/arm11/link_channel.h
	$(CC) -std=gnu11 -O2 -Wall -Wextra -isystem /usr/include -I../../include link_test.c ../../source/arm11/link_channel.c -lmgba -o $@

test: run-clean run-skew run-noise run-stall run-late run-off
run-%: link_test
	./link_test $(ROM) $*

clean:
	rm -f link_test
