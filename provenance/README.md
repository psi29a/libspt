# Provenance

`sessions/` has a file for every agent session that produced commits
(CLEANROOM.md, "Records"), named after its date, its role and the start of its
log's hash. `uv run tools/record_session.py` writes them; don't edit them by
hand. To see all of them as one table, from this folder:

```sh
awk 'FNR > 1 || NR == 1' sessions/*.tsv
```

A research session's log contains decompiled output, so only its SHA-256 is
here; the person in the file keeps the log. An implementation session's log
may be attached to its pull request.
