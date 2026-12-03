#  Shortcuts for the 15-418 parallel SAT project.
#
#  These work BOTH ways:
#    - from your Mac: each target syncs your code up and runs on GHC over ssh
#    - from inside ssh on GHC: each target just runs right here, no ssh hop
#
#  scripts/run.sh decides which, by looking at the hostname. So `make quiet`
#  does the right thing whether you are on your laptop or already logged in.
#
#  Run `make` with no arguments to see the list.
#
#  Override any setting on the command line, e.g.:
#      make triage CAP=300 PAR=8
#      make test HOST=ghc47.ghc.andrew.cmu.edu

#  NOTE: do not put trailing comments on these lines. Make would keep the
#  spaces before the '#' as part of the value and e.g. break the rsync target.

# ssh alias from ~/.ssh/config (ignored when already on GHC)
HOST ?= ghc
# where the repo lives on GHC (ignored when already on GHC)
DEST ?= ~/private/15418/SAT
# build parallelism
JOBS ?= 8
# where benchmark CNFs are staged on GHC. NOT in AFS -- quota.
# /tmp is local to each GHC machine, so stage, triage and re-time on ONE host.
CNFDIR ?= /tmp/sat-cnf
# output dir, on GHC and locally after `make fetch`
RESULTS ?= results
# triage CPU cap in seconds, and how many triage jobs at once
CAP ?= 200
PAR ?= 6
# repetitions per instance when re-timing
REPS ?= 3
# keep instances whose runtime is between LO and HI seconds
LO ?= 10
HI ?= 180
# instance and settings for one-off runs
CNF ?= benches/smoke-sat.cnf
WORKERS ?= 1
MODE ?= sequential

# Am I on GHC right now? Decides whether targets ssh out or run in place.
WHERE := $(shell hostname -s 2>/dev/null || uname -n)
ifneq (,$(findstring ghc,$(WHERE)))
ON_GHC := yes
endif

# Every remote command goes through this, so there is one place that knows
# whether to ssh or not.
RUN = HOST="$(HOST)" DEST="$(DEST)" scripts/run.sh

.DEFAULT_GOAL := help
.PHONY: help where push build test seq run minisat triage triage-status \
        in-band retime fetch quiet shell local clean distclean

help:
	@echo ""
ifdef ON_GHC
	@echo "  Running ON GHC ($(WHERE)) -- targets execute here, no ssh."
else
	@echo "  Running on your Mac -- targets sync to $(HOST) and run there."
endif
	@echo ""
	@echo "  CODE"
	@echo "    make where           show where commands will run"
	@echo "    make push            copy your code up to GHC (no-op when on GHC)"
	@echo "    make build           build Release"
	@echo "    make test            build, then run ctest"
	@echo "    make local           build without cmake (syntax checks only)"
	@echo "    make shell           ssh in, already cd'd into the project"
	@echo ""
	@echo "  BENCHMARKING (your part)"
	@echo "    make minisat         build the stock MiniSat baseline binary"
	@echo "    make quiet           is this machine busy? check before timing"
	@echo "    make triage          start the wide search for usable instances"
	@echo "    make triage-status   how far along is the triage?"
	@echo "    make in-band         list instances solved between $(LO)s and $(HI)s"
	@echo "    make retime          measure the clean times -> $(RESULTS)/times.tsv"
	@echo "    make fetch           pull $(RESULTS)/ to your Mac (no-op when on GHC)"
	@echo ""
	@echo "  ONE-OFF RUNS"
	@echo "    make seq CNF=path/to.cnf"
	@echo "    make run CNF=... MODE=static WORKERS=4"
	@echo ""
	@echo "  Settings: CNFDIR=$(CNFDIR) CAP=$(CAP) PAR=$(PAR) REPS=$(REPS) band=$(LO)-$(HI)s"
	@echo ""

where:
ifdef ON_GHC
	@echo "on GHC ($(WHERE)): commands run here, in $(CURDIR)"
else
	@echo "on your Mac ($(WHERE)): commands run on $(HOST) in $(DEST)"
endif

# ---------------------------------------------------------------- code

push:
ifdef ON_GHC
	@echo "already on GHC -- nothing to push"
else
	@bash scripts/push.sh "$(HOST)" "$(DEST)"
endif

build: push
	@$(RUN) 'cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j$(JOBS)'

test: build
	@$(RUN) 'ctest --test-dir build --output-on-failure'

local:
	@bash scripts/local-build.sh

shell:
ifdef ON_GHC
	@echo "you are already here ($(WHERE)), in $(CURDIR)"
else
	ssh $(HOST) -t "cd $(DEST) && exec \$$SHELL -l"
endif

# ---------------------------------------------------------------- benchmarking

minisat: push
	@$(RUN) 'bash scripts/build-stock-minisat.sh'

quiet:
	@$(RUN) 'bash scripts/quiet.sh'

triage: minisat
	@$(RUN) 'mkdir -p $(RESULTS) && nohup bash scripts/triage.sh ./minisat $(CNFDIR) $(CAP) $(PAR) > $(RESULTS)/triage.tsv 2> $(RESULTS)/triage.log < /dev/null &'
	@echo ""
	@echo "Triage started, detached. It keeps running if you log out."
	@echo "Check on it with:  make triage-status"

triage-status:
	@$(RUN) 'bash scripts/triage-status.sh $(RESULTS)/triage.tsv'

in-band:
	@$(RUN) 'bash scripts/in-band.sh $(RESULTS)/triage.tsv $(CNFDIR) $(LO) $(HI)'

retime:
	@$(RUN) 'bash scripts/in-band.sh $(RESULTS)/triage.tsv $(CNFDIR) $(LO) $(HI) > $(RESULTS)/in-band.txt && bash scripts/retime.sh ./minisat $(REPS) $(RESULTS)/in-band.txt > $(RESULTS)/times.tsv'
	@$(MAKE) --no-print-directory fetch
	@echo ""
	@echo "Clean times are in $(RESULTS)/times.tsv -- this is your deliverable."
	@echo "Read it with:  column -t -s'\t' $(RESULTS)/times.tsv"

fetch:
ifdef ON_GHC
	@echo "already on GHC -- results are in ./$(RESULTS)/"
else
	@mkdir -p $(RESULTS)
	@rsync -avz $(HOST):$(DEST)/$(RESULTS)/ ./$(RESULTS)/
endif

# ---------------------------------------------------------------- one-off runs

seq: build
	@$(RUN) './build/dssolver --mode sequential --workers 1 "$(CNF)"; rc=$$?; case $$rc in 10|20) exit 0 ;; *) exit $$rc ;; esac'

run: build
	@$(RUN) './build/dssolver --mode $(MODE) --workers $(WORKERS) "$(CNF)"; rc=$$?; case $$rc in 10|20) exit 0 ;; *) exit $$rc ;; esac'

# ---------------------------------------------------------------- cleanup

clean:
	@rm -rf build-local
	@$(RUN) 'rm -rf build minisat'

distclean: clean
	@rm -rf $(RESULTS)
