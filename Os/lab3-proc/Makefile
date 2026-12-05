obj-m += tsulab.o

all:
	@build_dir=$$(mktemp -d /tmp/tsulab-XXXXXX); \
	trap 'rm -rf "$$build_dir"' EXIT; \
	cp tsulab.c Makefile "$$build_dir/"; \
	$(MAKE) -C /lib/modules/$(shell uname -r)/build M="$$build_dir" modules && \
	cp "$$build_dir/tsulab.ko" .

clean:
	rm -f tsulab.ko
