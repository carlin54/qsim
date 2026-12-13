# qsim top-level Makefile.
#
#   make                build qsim.ko against KDIR (default: the test VM kernel
#                       if it has been built, else the running kernel)
#   make kernel         build the KASAN/lockdep debug kernel for the test VM
#   make test           build everything and run the test suite inside the VM
#   make shell          boot the VM with qsim loaded and drop into a shell
#   make plots          regenerate the README figures in docs/img/, in the VM
#   make unit           run the host-only Python tests (no kernel needed)
#   make lint           checkpatch.pl on the C sources, ruff on the Python
#   make clean
#
# The module is never loaded into the machine you build on: a driver bug
# would take that kernel down with it. See README.md, "Why a VM?".

QSIM_VM_DIR ?= $(HOME)/.cache/qsim-vm
KVER        ?= 6.18.67
VM_KDIR     := $(QSIM_VM_DIR)/linux-$(KVER)

ifneq ($(wildcard $(VM_KDIR)/vmlinux),)
KDIR ?= $(VM_KDIR)
else
KDIR ?= /lib/modules/$(shell uname -r)/build
endif

PYTHON ?= python3

.PHONY: all module kernel test shell plots unit lint clean

all: module

module:
	$(MAKE) -C $(KDIR) M=$(CURDIR)/qsim W=1 modules

kernel:
	KVER=$(KVER) QSIM_VM_DIR=$(QSIM_VM_DIR) scripts/build-kernel.sh

test: kernel
	$(MAKE) module KDIR=$(VM_KDIR)
	KVER=$(KVER) QSIM_VM_DIR=$(QSIM_VM_DIR) scripts/vm-run.sh test

shell: kernel
	$(MAKE) module KDIR=$(VM_KDIR)
	KVER=$(KVER) QSIM_VM_DIR=$(QSIM_VM_DIR) scripts/vm-run.sh shell

plots: kernel
	$(MAKE) module KDIR=$(VM_KDIR)
	KVER=$(KVER) QSIM_VM_DIR=$(QSIM_VM_DIR) scripts/vm-run.sh plots

unit:
	$(PYTHON) -m pytest -q tests/unit

lint:
	$(VM_KDIR)/scripts/checkpatch.pl --no-tree --terse --strict \
		--ignore FILE_PATH_CHANGES,SPDX_LICENSE_TAG,LINUX_VERSION_CODE \
		-f $(filter-out %.mod.c,$(wildcard qsim/*.c)) qsim/*.h
	$(PYTHON) -m ruff check pyqsim tests examples

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR)/qsim clean
