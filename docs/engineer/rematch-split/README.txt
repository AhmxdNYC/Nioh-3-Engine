rematch.cpp (6,440 lines) was split into rematch.cpp and 16 rm_*.cpp files. This folder proves once that nothing changed; no test runs it.

proof.py      py -I docs/engineer/rematch-split/proof.py 7b544a962 <last commit of the split>: every function of the old file against the new files,
              read functions put back as variables; every line that differs is listed.
proof.txt     its output.
dll.py        the built DLL before and after: texts (log lines, patterns, ini keys) and code size per function.
dll.txt       its output, plus patterns, hook calls and load-time variables.
coverage.txt  the functions the old pin of settings:test_catalog covered, and the file the new pin finds each one in.
