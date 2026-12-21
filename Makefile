.PHONY: all build test clean
all: build

build:
	./build.sh

test:
	./tests/run_tests.sh

clean:
	rm -f build/*.o build/kernel.elf build/W12PACK.DAT
	rm -rf iso_root
	rm -f Windows12_chatgpt_version.iso Windows12_chatgpt_version.iso.sha256
