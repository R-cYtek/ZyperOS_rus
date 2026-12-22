CHECKS += check-wipe
#| a secret cleared with `src/wipe.h` is gone at -O2, where the compiler drops a plain `memset`, and
#| Player 2's PIN is made with it
