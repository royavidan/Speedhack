MAKE ?= mingw32-make

.PHONY: all release debug clean dll injector app

all: dll injector app

release:
	$(MAKE) -C SpeedhackDLL release
	$(MAKE) -C Injector release
	$(MAKE) -C MainApp release

debug:
	$(MAKE) -C SpeedhackDLL debug
	$(MAKE) -C Injector debug
	$(MAKE) -C MainApp debug

dll:
	$(MAKE) -C SpeedhackDLL all

injector:
	$(MAKE) -C Injector all

app:
	$(MAKE) -C MainApp all

clean:
	$(MAKE) -C SpeedhackDLL clean
	$(MAKE) -C Injector clean
	$(MAKE) -C MainApp clean
