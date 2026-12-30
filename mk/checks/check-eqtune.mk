CHECKS += check-eqtune
#@ handhelds
#| the speaker's tuning (Improved Speaker's chain) on test tones: off touches nothing, each kind of
#| band does what its curve says, the compressor holds a tone where its threshold and ratio put
#| it, the limiter lets no sample past its ceiling, a change moves with no click, and the cost of
#| a second of 48 kHz stereo; a change turned back half way leaves the sound as it came from the
#| sample where it ended; its shared file and a profile's text read back what was written; the
#| output that follows the file tunes the sum, leaves it to the sample while the sound is not on
#| the speaker or a recording listens, and takes the tuning back after; and every profile in
#| `res/speaker` is one the launcher takes, named for a handheld
