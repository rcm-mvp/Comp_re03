# IM110 Recitation 3 Makefile
PROGS = lash
EXTRA_PROGS = spin split int tstp fpe conduit
CXX = g++

LIB_SRC = lash-signal.cc lash-job-list.cc lash-job.cc lash-process.cc lash-parse-utils.cc \
          lash-parser/scanner.cc lash-parser/parser.cc lash-parser/lash-parse.cc lash-parser/lash-readline.cc lash-parser/string-utils.cc

WARNINGS = -Wall -pedantic -Wno-unused-function -Wno-vla
DEPS = -MMD -MF $(@:.o=.d)
DEFINES =
INCLUDES = -I/usr/local/include

CXXFLAGS = -g $(WARNINGS) -O0 -std=c++20 $(DEFINES) $(INCLUDES)
LDFLAGS = -lreadline -ll

LIB_OBJ = $(patsubst %.cc,%.o,$(patsubst %.S,%.o,$(LIB_SRC)))
LIB_DEP = $(patsubst %.o,%.d,$(LIB_OBJ))
LIB = lash.a

PROGS_SRC = $(patsubst %,%.cc,$(PROGS))
PROGS_OBJ = $(patsubst %.cc,%.o,$(patsubst %.S,%.o,$(PROGS_SRC)))
PROGS_DEP = $(patsubst %.o,%.d,$(PROGS_OBJ))

EXTRA_PROGS_SRC = $(patsubst %,%.cc,$(EXTRA_PROGS))
EXTRA_PROGS_OBJ = $(patsubst %.cc,%.o,$(patsubst %.S,%.o,$(EXTRA_PROGS_SRC)))
EXTRA_PROGS_DEP = $(patsubst %.o,%.d,$(EXTRA_PROGS_OBJ))

default: $(PROGS) $(EXTRA_PROGS)

lash-parser/parser.cc lash-parser/scanner.cc:
	make -C lash-parser

lash-parser/parser.o: lash-parser/parser.cc
lash-parser/scanner.o: lash-parser/scanner.cc

lash: %:%.o $(LIB)
	$(CXX) $^ $(LDFLAGS) -o $@

$(LIB): $(LIB_OBJ)
	rm -f $@
	ar r $@ $^
	ranlib $@

$(EXTRA_PROGS): %:%.o
	$(CXX) $^ -o $@

clean::
	make -C lash-parser clean
	rm -f $(PROGS) $(PROGS_OBJ) $(PROGS_DEP)
	rm -f $(EXTRA_PROGS) $(EXTRA_PROGS_OBJ) $(EXTRA_PROGS_DEP)
	rm -f $(LIB) $(LIB_DEP) $(LIB_OBJ)

spartan:: clean
	make -C lash-parser spartan
	\rm -fr *~

.PHONY: all clean spartan

-include $(LIB_DEP) $(PROGS_DEP) $(EXTRA_PROG_DEP)
