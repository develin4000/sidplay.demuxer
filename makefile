# $VER: makefile 1.0 (21.12.2026)  sidplay.demuxer

VERSION     =   50

CC = ppc-morphos-gcc-9
CXX = ppc-morphos-g++-9
LIBVSTRING = libvstring/
SIDLIB = libsidplayfp/src

CFLAGS += -noixemul -O2 -fno-toplevel-reorder -fomit-frame-pointer -mno-prototype -mcpu=604e -mmultiple -DUSE_INLINE_STDARG
CFLAGS += -W -Wall -Wpointer-arith -Wno-parentheses -fno-asynchronous-unwind-tables
CFLAGS += -I$(LIBVSTRING) -I. -Iport

# libsidplayfp: C++17 without exceptions or RTTI (see port/sp_except.h)
SIDDEFS = -DSIDPLAY_DEMUXER -DHAVE_CONFIG_H -D__STDC_LIMIT_MACROS -D__STDC_CONSTANT_MACROS \
          -I. -Iport -I$(SIDLIB) -I$(SIDLIB)/sidtune
CXXFLAGS = -noixemul -O2 -fomit-frame-pointer -mcpu=604e -std=c++17 -fno-exceptions -fno-rtti \
           -fno-asynchronous-unwind-tables -W -Wall -Wno-unused-parameter $(SIDDEFS)
# its C files (emu8950), with malloc() going to the pools
SIDCFLAGS = -noixemul -O2 -fomit-frame-pointer -mcpu=604e -fno-asynchronous-unwind-tables \
            -include port/sp_cmalloc.h -Iport
# own C library functions: keep GCC from turning their loops into calls to themselves
LIBCFLAGS = -fno-builtin -fno-tree-loop-distribute-patterns

LD = $(CXX)
LDFLAGS = -nostartfiles -nostdlib -noixemul -L$(LIBVSTRING) -Wl,-Map,$(OUTPUT).map

# From libstdc++ only tree.o (std::map, std::set), from libnix's libc.a only
# the maths functions; the check after linking makes sure of it.
LIBSTDCXX := $(shell $(CXX) -noixemul -print-file-name=libstdc++.a)
LIBNIXC = /gg/ppc-morphos/lib/libnix/libc.a
LIBS = -lvstring $(LIBSTDCXX) $(LIBNIXC) -lgcc
ALLOWED_MEMBERS = tree.o e_exp.o s_sin.o s_cos.o e_sqrt.o s_floor.o s_ceil.o \
                  k_sin.o k_cos.o k_rem_pio2.o e_rem_pio2.o s_scalbn.o s_copysign.o s_fabs.o

STRIP = ppc-morphos-strip --strip-unneeded --remove-section .comment
DOCPATH = ../../../docs/
DIST = /ram/
RELEASE = /ram/
VER := $(shell grep "define VERS " class_version.h | cut -d " " -f 5 | tr -d "\042" )
OUTPUT = sidplay.demuxer

SID_CXX = $(sort $(shell find $(SIDLIB) -name '*.cpp'))
SID_OBJS = $(SID_CXX:.cpp=.o) $(SIDLIB)/libs/emu8950/emu8950.o $(SIDLIB)/libs/emu8950/emuadpcm.o
PORT_OBJS = port/sp_rt_morphos.o port/sp_libc_morphos.o port/sp_cxxrt.o port/sp_cxx_morphos.o
OBJS = class.o sp_engine.o sp_songlen.o sp_port.o $(PORT_OBJS) $(SID_OBJS)

ROOTPATH = ../../../../../../
-include $(ROOTPATH)SDK.global

#===============================================================================

.PHONY: all dist clean install install-iso single-dist release check-link

all: $(OUTPUT)

dist: $(OUTPUT)

clean:
	-rm -f $(OBJS) *.bak *.s *.db *.map $(OUTPUT) recognize recognize.db
	make -C $(LIBVSTRING) clean

install: all
	mkdir -p /SYS/Classes/Multimedia
	cp $(OUTPUT) /SYS/Classes/Multimedia/
	-flushlib $(OUTPUT)

install-iso: all
	mkdir -p $(ISOPATH)MorphOS/Classes/Multimedia
	cp $(OUTPUT) $(ISOPATH)MorphOS/Classes/Multimedia/

doc: $(OUTPUT).doc $(OUTPUT).guide $(OUTPUT).html

single-dist: $(OUTPUT) doc
	echo $(OUTPUT)-$(VER)
	mkdir -p $(OUTPUT)-$(VER)
	cp $(OUTPUT) $(OUTPUT)-$(VER)
	cp $(DOCPATH)guide/$(OUTPUT).guide $(OUTPUT)-$(VER)/
	cp $(DOCPATH)text/$(OUTPUT).doc $(OUTPUT)-$(VER)/
	cd $(OUTPUT)-$(VER); md5sum $(OUTPUT) >$(OUTPUT).md5
	rm -rf $(DIST)$(OUTPUT)-$(VER)
	mv $(OUTPUT)-$(VER) $(DIST)
	cd $(DIST); lha -r a $(OUTPUT)-$(VER).lha $(OUTPUT)-$(VER)

release: $(OUTPUT) doc
	mkdir -p $(RELEASE)Reggae
	mkdir -p $(RELEASE)Reggae/classes
	cp $(OUTPUT) $(RELEASE)Reggae/classes
	mkdir -p $(RELEASE)Reggae/docs
	mkdir -p $(RELEASE)Reggae/docs/guide
	cp $(DOCPATH)guide/$(OUTPUT).guide $(RELEASE)Reggae/docs/guide/
	mkdir -p $(RELEASE)Reggae/docs/html
	cp $(DOCPATH)html/$(OUTPUT).html $(RELEASE)Reggae/docs/html/
	mkdir -p $(RELEASE)Reggae/docs/text
	cp $(DOCPATH)text/$(OUTPUT).doc $(RELEASE)Reggae/docs/text/

sdk:
	@$(AUTODOC) $(AUTODOCFLAGS) -o $(OUTPUT).$(AUTODOCPOSTFIX) class.c
	mkdir -p $(SDKPATH)$(SDKROOT)$(SDKDOCSREGGAE)
	cp $(OUTPUT).$(AUTODOCPOSTFIX) $(SDKPATH)$(SDKROOT)$(SDKDOCSREGGAE)

#===============================================================================

$(OUTPUT).db: $(OBJS) recognize lib_vstring
	$(LD) $(LDFLAGS) $(OBJS) $(LIBS) -o $(OUTPUT).db
	$(MAKE) --no-print-directory check-link
	ppc-morphos-objcopy --add-section .dtcode=recognize $(OUTPUT).db
	ppc-morphos-objcopy --set-section-flags .dtcode=readonly $(OUTPUT).db

$(OUTPUT): $(OUTPUT).db
	$(STRIP) $(OUTPUT).db -o $(OUTPUT)

# Only the archive members named in ALLOWED_MEMBERS may be linked in, and
# nothing that needs constructors run.
check-link:
	@bad=`grep -oE '(libc|libstdc\+\+)\.a\([^)]*\)' $(OUTPUT).map | sed -E 's/.*\((.*)\)/\1/' | sort -u | \
	      grep -vxF $(addprefix -e ,$(ALLOWED_MEMBERS)) || true`; \
	 if [ -n "$$bad" ]; then echo "check-link: unexpected members of libc.a or libstdc++.a linked:" $$bad; exit 1; fi
	@if ppc-morphos-objdump -h $(OUTPUT).db | grep -qE ' \.(ctors|dtors|init_array|fini_array) '; then \
	   echo "check-link: static constructors or destructors linked in"; exit 1; fi
	@echo "check-link: ok"

recognize.db: recognize.c mus_detect.h class_version.h
	$(CC) -noixemul -s -O2 -fno-toplevel-reorder -nostdlib -o recognize.db recognize.c -labox

recognize: recognize.db
	ppc-morphos-objcopy -R .comment recognize.db recognize

$(OUTPUT).doc:
	robodoc class.c $@ ASCII TOC SORT
	mv $@ $(DOCPATH)text/

$(OUTPUT).guide:
	robodoc class.c $@ GUIDE SORT
	mv $@ $(DOCPATH)guide/

$(OUTPUT).html:
	robodoc class.c $@ HTML SORT
	mv $@ $(DOCPATH)html/


lib_vstring:
	make -C $(LIBVSTRING)

#===============================================================================

SP_H = sp_engine.h sp_songlen.h sp_port.h port/sp_rt.h port/sp_except.h

class.o: class.c class_version.h debug.h $(SP_H)

sp_songlen.o: sp_songlen.c sp_songlen.h

sp_port.o: sp_port.c sp_port.h sp_engine.h

port/sp_rt_morphos.o: port/sp_rt_morphos.c port/sp_rt.h port/sp_except.h

port/sp_libc_morphos.o: port/sp_libc_morphos.c port/sp_rt.h
	$(CC) $(CFLAGS) $(LIBCFLAGS) -c $< -o $@

sp_engine.o: sp_engine.cpp $(SP_H)
	$(CXX) $(CXXFLAGS) -c $< -o $@

port/%.o: port/%.cpp port/sp_rt.h port/sp_except.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(SIDLIB)/%.o: $(SIDLIB)/%.cpp port/config.h port/sp_except.h
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(SIDLIB)/libs/emu8950/%.o: $(SIDLIB)/libs/emu8950/%.c port/sp_cmalloc.h
	$(CC) $(SIDCFLAGS) -c $< -o $@
