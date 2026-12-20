BUILD ?= build
GEN := $(BUILD)/gen
LRAMA ?= bundle exec lrama
CFLAGS ?= -O1 -g
# The compiler evaluates target constants with x87 long double.
TARGET_ARCH := $(if $(filter Darwin,$(shell uname -s)),-arch x86_64)
WARN := $(TARGET_ARCH) -std=c17 -pedantic -Wall -Wextra
CPPFLAGS += -I. -I$(GEN)
SRC := $(wildcard src/*/*.c src/target/*/*.c)
OBJ := $(SRC:%.c=$(BUILD)/%.o) $(GEN)/parser.o $(GEN)/expr.o

.DELETE_ON_ERROR:
.PHONY: all parser grammar-check test clean
all: $(BUILD)/lrcc

parser: $(GEN)/parser.c $(GEN)/parser.h $(GEN)/parser.output $(GEN)/expr.c $(GEN)/expr.output

grammar-check: all
	LANG=C.UTF-8 LRAMA="$(LRAMA)" ruby tools/check_grammar.rb $(BUILD)

$(GEN)/parser.c: src/parse/c23.y
$(GEN)/parser.c: HEADER = --header=$(GEN)/parser.h
$(GEN)/expr.c: src/pp/expr.y
$(GEN)/parser.c $(GEN)/expr.c: Gemfile Gemfile.lock
	@mkdir -p $(@D)
	LANG=C.UTF-8 $(LRAMA) -W $(HEADER) -o $@ \
	    -r states,solved,lookaheads,rules,terms --report-file=$(@:.c=.output) $(filter %.y,$^)

$(GEN)/parser.h $(GEN)/parser.output: $(GEN)/parser.c
$(GEN)/expr.output: $(GEN)/expr.c
$(GEN)/parser.h $(GEN)/parser.output $(GEN)/expr.output:
	@test -f $@ || $(MAKE) -B $<

$(OBJ): Makefile

$(GEN)/parser.o: $(GEN)/parser.h
$(GEN)/%.o: $(GEN)/%.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -Wno-unused-parameter -MMD -MP -c -o $@ $<

$(filter $(BUILD)/src/parse/%,$(OBJ)): $(GEN)/parser.h
$(BUILD)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -MMD -MP -c -o $@ $<

$(BUILD)/include/%.h: include/%.h
	@mkdir -p $(@D)
	cp $< $@

$(BUILD)/liblrcc.a: src/rt/bitint.c src/rt/bitint.h
	@mkdir -p $(@D)
	$(CC) -O2 $(WARN) -c -o $(BUILD)/bitint.o $<
	$(AR) rcs $@ $(BUILD)/bitint.o

$(BUILD)/lrcc: $(OBJ) | $(BUILD)/liblrcc.a $(patsubst include/%,$(BUILD)/include/%,$(wildcard include/*.h))
	$(CC) $(TARGET_ARCH) $(CFLAGS) $(LDFLAGS) -o $@ $^

-include $(OBJ:.o=.d)

test: all
	ruby tools/run_tests.rb $(BUILD)/lrcc

.PHONY: conformance c23
conformance: all
	ruby tools/conformance.rb --strict $(BUILD)/lrcc

c23: all
	ruby tools/c23.rb $(BUILD)/lrcc

clean:
	rm -rf $(BUILD)

.PHONY: dist corpus
dist:
	$(MAKE) BUILD=build parser
	@mkdir -p $(BUILD)
	ruby tools/dist.rb $(BUILD)

corpus: all
	ruby tools/jourdan.rb $(BUILD)/lrcc
	ruby tools/corpus.rb $(BUILD)/lrcc
	ruby tools/corpus.rb --compare $(BUILD)/lrcc

.PHONY: bootstrap
bootstrap: all
	ruby tools/compare_stages.rb $(BUILD)

.PHONY: projects sqlite
projects: all
	ruby tools/projects.rb $(BUILD)

sqlite: all
	ruby tools/projects.rb $(BUILD) sqlite

.PHONY: differential
differential: all
	ruby tools/differential.rb $(BUILD)
