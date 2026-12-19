CC      := gcc
CFLAGS  := -O2 -Wall -Wextra -Werror -std=c11

HV_BINS := HV01 HV02 HV03 HV04 HV05 HV06 HV07 HV08 HV09 HV10 HV11
DD_BINS := DD01 DD02 DD03
ALL     := $(HV_BINS) $(DD_BINS)

.PHONY: all clean

all: $(ALL)

$(HV_BINS) DD02 DD03: %: %.c test_helper.h
	$(CC) $(CFLAGS) $< -o $@

DD01: DD01.c
	$(CC) $(CFLAGS) -pthread $< -o $@

clean:
	rm -f $(ALL)
