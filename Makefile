KDIR      ?= /lib/modules/$(shell uname -r)/build
PWD       := $(shell pwd)
BUILDDIR  := $(PWD)/build
KBUILD_MF := $(BUILDDIR)/Makefile
QSIMDIR   := $(PWD)/qsim

.PHONY: all install clean

# Create a tiny kbuild Makefile + symlinked source in ./build
$(KBUILD_MF):
	mkdir -p $(BUILDDIR)
	# Symlink all source files
	ln -sf $(QSIMDIR)/main.c $(BUILDDIR)/main.c
	ln -sf $(QSIMDIR)/channels.c $(BUILDDIR)/channels.c
	ln -sf $(QSIMDIR)/attrs.c $(BUILDDIR)/attrs.c
	ln -sf $(QSIMDIR)/signal.c $(BUILDDIR)/signal.c
	ln -sf $(QSIMDIR)/iio.c $(BUILDDIR)/iio.c
	ln -sf $(QSIMDIR)/buffer.c $(BUILDDIR)/buffer.c
	ln -sf $(QSIMDIR)/trigger.c $(BUILDDIR)/trigger.c
	ln -sf $(QSIMDIR)/qsim.h $(BUILDDIR)/qsim.h
	# Create Makefile for kbuild
	echo "obj-m += qsim.o" > $(KBUILD_MF)
	echo "qsim-objs := main.o channels.o attrs.o signal.o iio.o buffer.o trigger.o" >> $(KBUILD_MF)

all: $(KBUILD_MF)
	$(MAKE) -C $(KDIR) M=$(BUILDDIR) EXTRA_CFLAGS="-DQSIM_DEBUG_ENABLE" modules

install: all
	$(MAKE) -C $(KDIR) M=$(BUILDDIR) modules_install
	depmod -a

clean:
	@if [ -d "$(BUILDDIR)" ]; then \
		$(MAKE) -C $(KDIR) M=$(BUILDDIR) clean || true; \
	fi
	rm -rf $(BUILDDIR)