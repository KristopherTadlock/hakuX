# Changes to FEX carried here

`external/fex` is the upstream author's fork, used as it is. What this fork
changes in it is here, as patches from its root, and `native/cmake/fex.cmake`
applies them when it configures (once: a patch that is in already is left).

- `0001-interrupt-test-at-loops.patch`: guest code tests for an interrupt at
  a unit's entry points and where its loops close, no longer at every block.
  In OutRun 2 on a Cortex-A55 the game's thread needs 14 % fewer cycles a
  frame. `tests/native/sysops/irq.asm` and `irq_loop.asm` hold it to that:
  neither ends if a loop has no test.
