# Momus

Momus is an opinionated pipeline that finds faults in high-integrity C/C++ code.
One command runs compilers, analyzers, tests, random input, provers and an emulated chip on the code, in a sandbox with fixed tool versions.

**Status:** the first version is being written, and there is nothing to run yet. This is how it will work:

```sh
momus              # the fast checks, up to the first finding
momus full         # then the slow ones: proofs, coverage, mutation
momus full report  # everything to the end, with every fault listed
```

## What a pass means

- Every finding is a fact shown by a compiler, an analyzer, a run or a proof. There are no scores.
- Silence is no pass. A check that crashed, hung or tested nothing fails the run.
- Every check first has to catch a fault planted for it.
- No version ships unless Momus passes on its own code.

## Two bars

| Bar | For | Asks for |
|---|---|---|
| `critical` | C | every check, proofs included |
| `standard` | C++, and C that decides nothing | two compilers, clang-tidy, tests under memory and thread checkers |

A `momus.conf` in your project names each part of the code and its bar. Momus is written in C and runs on Linux.

In Greek myth, Momus found fault with everything the gods made.
