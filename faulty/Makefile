obj-m := sbpipe_faulty.o
KDIR ?= /lib/modules/$(shell uname -r)/build

ifeq ($(origin CC),default)
CC := gcc
endif

.PHONY: all clean

all:
	$(MAKE) -C "$(KDIR)" M="$(CURDIR)" CC="$(CC)" modules

clean:
	$(MAKE) -C "$(KDIR)" M="$(CURDIR)" clean
