# All paths are relative to the repository root. Python drives IDO on every host.
ifeq ($(OS),Windows_NT)
PYTHON ?= python
else
PYTHON ?= python3
endif

.PHONY: all setup tools extract mod verify check controls link test clean help

all:
	$(PYTHON) tools/build.py

setup:
	$(PYTHON) tools/setup.py

tools:
	$(PYTHON) tools/setup.py --tools-only

extract:
	$(PYTHON) tools/build.py --extract

mod:
	$(PYTHON) tools/build.py --mod

verify:
	$(PYTHON) tools/check.py --rom

check:
	$(PYTHON) tools/check.py

controls:
	$(PYTHON) tools/check.py --controls

link:
	$(PYTHON) tools/check.py --link

test:
	$(PYTHON) -B -m unittest discover -s tests -p "test_*.py"

clean:
	$(PYTHON) tools/clean.py

help:
	@echo "make setup     Validate your PAL dump, install tools and extract the private inputs"
	@echo "make tools     Install tools only"
	@echo "make extract   Refresh the private inputs from the original ROM"
	@echo "make           Build build/linked.z64 and require the PAL SHA-256"
	@echo "make mod       Build a custom build/mod.z64 from edited sources"
	@echo "make verify    Compare with your original and write build/rebuilt.z64"
	@echo "make check     Compare indexed functions against your original"
	@echo "make link      Check IDO object placement against your original"
	@echo "make controls  Run local checks with deliberate errors and bounded MIPS tests"
	@echo "make test      Run tests without a ROM or IDO"
	@echo "make clean     Remove known outputs and keep the extracted inputs"
