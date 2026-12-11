KOBJ += \
	drivers/block/interface.o \
	drivers/block/operations.o \
	drivers/block/floppy.o

ifeq ($(ARCH), i386)
include drivers/block/x86floppy/Makefile
endif

include drivers/block/ata/Makefile
include drivers/block/scsi/Makefile
