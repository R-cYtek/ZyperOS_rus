CHECKS += check-core-stamp
#| the patched cores' stamps (mk/core-stamp.sh): a stamped core passes; a core built before a patch
#| changed, one changed after its stamp, one with no stamp and a patch no core claims each fail,
#| with what to run; a patch several cores are built with (SHARED: the libco one) is in each of
#| their stamps, and a change to it makes all of them stale and no other
