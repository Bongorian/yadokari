UPDATE_LIBS = $(CIRCLEHOME)/lib/net/libnet.a $(CIRCLEHOME)/lib/sched/libsched.a $(CIRCLEHOME)/lib/usb/gadget/libusbgadget.a

# Bare-metal GCC does not support retain; keep the signed identity as an
# explicit linker root in both application and recovery section-GC builds.
LDFLAGS += --undefined=GrooveUpdateIdentity
